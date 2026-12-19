#!/usr/bin/env python3
"""Emulate a PSP-300 camera over USB, with video from FFmpeg.

As with the GPS emulator, the computer is the USB host and the PSP the
device. The protocol comes from static analysis of usbcam.prx 6.61
(docs/psp-usb-accessories-661.md, section 5) and has not been tested
against a real PSP:

* PSP -> camera: 4-byte-header messages on interrupt IN endpoint 0x81
  (``[u16 LE type 2 or 3][u8 cmd][u8 len][payload]``).
* Replies to queries: vendor control request OUT 0x41/0x09 with
  wValue = the command being answered.
* Video: isochronous OUT, 896-byte packets. Each frame is a JPEG whose
  first segment after SOI is a comment (FF FE) holding the frame's total
  size as u32 LE. A packet shorter than 896 bytes ends the frame.

``--self-test`` runs the exchange against a simulated PSP instead.
"""
from __future__ import annotations

import argparse
import queue
import shlex
import struct
import subprocess
import sys
import threading
import time

SONY_VID = 0x054C
CAM_PIDS = (0x0282, 0x0251)
ACC_TYPE_CAM = 2
ISO_PACKET = 896

# Wire resolution code (start block byte 1) -> (width, height).
RESOLUTIONS = {6: (160, 120), 5: (176, 144), 4: (320, 240), 3: (352, 288), 8: (360, 272),
               7: (480, 272), 2: (640, 480), 1: (1024, 768), 9: (1280, 960)}
WIRE_CODE = {v: k for k, v in RESOLUTIONS.items()}
FRAMERATES = [3.75, 5, 7.5, 10, 15, 20, 30, 60]  # PspUsbCamFrameRate, start block byte 2

CMD_NAMES = {
    0x01: 'start', 0x02: 'stop', 0x05: 'zoom', 0x06: 'ioctl 0x0A', 0x09: 'get version',
    0x2B: 'get status', 0x40: 'get 0x40', 0x41: 'set 0x41', 0x43: 'get 0x43', 0x44: 'set 0x44',
    0xA0: 'resolution', 0xA4: 'saturation', 0xA5: 'brightness', 0xA6: 'contrast',
    0xA7: 'sharpness', 0xA9: 'anti-flicker', 0xAC: 'effect', 0xAF: 'EV level',
}
QUERIES = {0x09, 0x2B, 0x40, 0x43}  # usbcam waits for a 0x41/0x09 reply to these


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, file=sys.stderr, flush=True)


# ------------------------------------------------------------------ frames

def parse_start(block: bytes) -> dict:
    """Decode the parts of the 32-byte start block that the emulator needs."""
    code = block[1]
    fps_index = block[2]
    return {
        'sensor_code': block[0],
        'size': RESOLUTIONS.get(code, (480, 272)),
        'fps': FRAMERATES[fps_index] if fps_index < len(FRAMERATES) else 30,
        'max_frame': struct.unpack_from('<I', block, 0x1A)[0] or 0x8000,
        'adjust': tuple(block[6:10]),  # saturation, brightness, contrast, sharpness as sent
    }


def wrap_frame(jpeg: bytes) -> bytes:
    """Insert the size comment after SOI and pad so the frame ends with a short packet."""
    if jpeg[:2] != b'\xff\xd8':
        raise ValueError('not a JPEG')
    total = len(jpeg) + 8
    pad = 1 if total % ISO_PACKET == 0 else 0
    total += pad
    return b'\xff\xd8\xff\xfe\x00\x06' + struct.pack('<I', total) + jpeg[2:] + b'\x00' * pad


def split_jpegs(buf: bytearray):
    """Pop complete JPEG images (SOI..EOI) from an MJPEG byte stream."""
    out = []
    while True:
        s = buf.find(b'\xff\xd8')
        if s < 0:
            del buf[:max(0, len(buf) - 1)]
            return out
        e = buf.find(b'\xff\xd9', s + 2)
        if e < 0:
            del buf[:s]
            return out
        out.append(bytes(buf[s:e + 2]))
        del buf[:e + 2]


class FfmpegSource:
    """Runs ffmpeg and keeps the latest encoded frame at the size and rate the PSP asked for."""

    def __init__(self, input_args, quality):
        self.input_args = input_args
        self.quality = quality
        self.proc = None
        self.frames = queue.Queue(maxsize=2)

    def start(self, size, fps):
        self.stop()
        w, h = size
        cmd = (['ffmpeg', '-hide_banner', '-loglevel', 'error'] + self.input_args
               + ['-vf', 'scale=%d:%d:force_original_aspect_ratio=decrease,'
                         'pad=%d:%d:(ow-iw)/2:(oh-ih)/2,fps=%s' % (w, h, w, h, fps),
                  '-an', '-c:v', 'mjpeg', '-pix_fmt', 'yuvj422p', '-q:v', str(self.quality),
                  '-f', 'mjpeg', '-'])
        log('ffmpeg:', ' '.join(shlex.quote(c) for c in cmd))
        self.proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stdin=subprocess.DEVNULL)
        threading.Thread(target=self._read, args=(self.proc,), daemon=True).start()

    def _read(self, proc):
        buf = bytearray()
        while True:
            chunk = proc.stdout.read(65536)
            if not chunk:
                return
            buf += chunk
            for jpeg in split_jpegs(buf):
                if self.frames.full():
                    try:
                        self.frames.get_nowait()
                    except queue.Empty:
                        pass
                self.frames.put(jpeg)

    def get(self, timeout):
        try:
            return self.frames.get(timeout=timeout)
        except queue.Empty:
            return None

    def stop(self):
        if self.proc:
            self.proc.kill()
            self.proc.wait()
            self.proc = None
        while not self.frames.empty():
            self.frames.get_nowait()


# ------------------------------------------------------------------ transports

class UsbTransport:
    def __init__(self, bus=None, address=None, reply_index=None):
        import usb.core
        import usb.util
        self.usb = usb
        U = usb.util

        def match(d):
            return (d.idVendor == SONY_VID and d.idProduct in CAM_PIDS
                    and (bus is None or d.bus == bus) and (address is None or d.address == address))
        dev = usb.core.find(custom_match=match)
        if dev is None:
            raise SystemExit('no PSP in camera mode found (VID 054C, PID 0282 or 0251)')
        self.dev = dev
        log('PSP %04x:%04x on bus %s address %s' % (dev.idVendor, dev.idProduct, dev.bus, dev.address))
        try:
            dev.set_configuration()
        except usb.core.USBError as e:
            log('set_configuration:', e)
        self.interfaces, self.intr_in, self.iso_out, self.cam_interface = [], None, None, None
        for intf in dev.get_active_configuration():
            self.interfaces.append(intf.bInterfaceNumber)
            log('  interface %d class %02x endpoints %s' % (intf.bInterfaceNumber, intf.bInterfaceClass,
                ' '.join('%02x' % e.bEndpointAddress for e in intf)))
            for e in intf:
                kind, out = U.endpoint_type(e.bmAttributes), U.endpoint_direction(e.bEndpointAddress) == U.ENDPOINT_OUT
                if kind == U.ENDPOINT_TYPE_INTR and not out and self.intr_in is None:
                    self.intr_in = e
                if kind == U.ENDPOINT_TYPE_ISO and out and self.iso_out is None:
                    self.iso_out = e
                if kind == U.ENDPOINT_TYPE_BULK and out and self.cam_interface is None and intf.bInterfaceClass == 0xFF:
                    self.cam_interface = intf.bInterfaceNumber
            try:
                if dev.is_kernel_driver_active(intf.bInterfaceNumber):
                    dev.detach_kernel_driver(intf.bInterfaceNumber)
            except (NotImplementedError, usb.core.USBError):
                pass
        if self.intr_in is None or self.iso_out is None:
            raise SystemExit('PSP descriptors lack the interrupt IN or the isochronous OUT endpoint')
        if reply_index is not None:
            self.cam_interface = reply_index
        log('interrupt IN %02x, video OUT %02x, replies to interface %s' % (
            self.intr_in.bEndpointAddress, self.iso_out.bEndpointAddress, self.cam_interface))

    def control_in(self, req_type, req, value, index, length):
        return bytes(self.dev.ctrl_transfer(req_type, req, value, index, length, timeout=1000))

    def control_out(self, req_type, req, value, index, data):
        self.dev.ctrl_transfer(req_type, req, value, index, data, timeout=1000)

    def reply(self, cmd, data):
        self.dev.ctrl_transfer(0x41, 0x09, cmd, self.cam_interface or 0, data, timeout=1000)

    def read_message(self, timeout_ms):
        try:
            return bytes(self.intr_in.read(64, timeout=timeout_ms))
        except self.usb.core.USBTimeoutError:
            return None

    def write_video(self, data):
        # pyusb sends full 896-byte packets and a shorter last one.
        self.iso_out.write(data, timeout=2000)


class SimulatedPsp:
    """usbacc + usbcam as far as the emulator sees them, with a model of the frame assembler
    usbcam uses for camera firmware below 0x500 (usbcam 0x4f04, 0x30e0)."""

    def __init__(self, size=(480, 272), fps_index=6, max_frame=0x8000, buffer_half=0x10000):
        self.interfaces = [0, 1, 2]
        self.cam_interface = 1
        self.authenticated = False
        self.replies = {}
        self.frames = []
        self.buffer_half = buffer_half
        self.declared, self.acc, self.flags = 0, bytearray(), 1
        block = bytearray(32)
        block[0], block[1], block[2] = WIRE_CODE[(640, 480)], WIRE_CODE[size], fps_index
        struct.pack_into('<I', block, 0x1A, max_frame)
        self.pending = [self._msg(2, 0x2B, b''), self._msg(3, 0x09, b''),
                        self._msg(2, 0xA5, b'\x80'), self._msg(2, 0x01, bytes(block))]

    @staticmethod
    def _msg(kind, cmd, payload):
        return struct.pack('<HBB', kind, cmd, len(payload)) + payload

    def control_in(self, req_type, req, value, index, length):
        ok = index == self.cam_interface and value == ACC_TYPE_CAM
        self.authenticated |= ok
        return bytes([0 if ok else 1])

    def control_out(self, req_type, req, value, index, data):
        assert self.authenticated and (req_type, req) == (0x41, 0x01)

    def reply(self, cmd, data):
        self.replies[cmd] = bytes(data)

    def read_message(self, timeout_ms):
        if self.pending:
            return self.pending.pop(0)
        time.sleep(timeout_ms / 1000.0)
        return None

    def write_video(self, data):
        # The host splits into 896-byte packets; a short packet ends the PSP's transfer, and
        # the completion handler cuts each transfer into 896-byte blocks.
        for i in range(0, len(data), ISO_PACKET):
            self._block(data[i:i + ISO_PACKET])

    def _block(self, b):
        if b[:2] == b'\xff\xd8':
            if b[2:4] == b'\xff\xfe':
                if self.flags & 1:
                    self.flags &= ~3
                self.declared = struct.unpack_from('<I', b, 6)[0]
                if self.declared > self.buffer_half:
                    self.flags |= 3
            else:
                self.flags |= 2
        if self.flags & 2:
            return
        self.acc += b
        if len(self.acc) > self.buffer_half:
            self.flags |= 3
            self.acc = bytearray()
            return
        if len(b) < ISO_PACKET:
            self.flags |= 1
            if self.declared == len(self.acc):
                self.frames.append(bytes(self.acc))
            self.acc = bytearray()


# ------------------------------------------------------------------ emulator

class CamEmulator:
    def __init__(self, transport, source, version=0x0100, status=0, type_mask=ACC_TYPE_CAM):
        self.t = transport
        self.source = source
        self.version = version
        self.status = status
        self.type_mask = type_mask
        self.mode = None
        self.sent = 0
        self.dropped = 0

    def authenticate(self):
        for index in self.t.interfaces:
            try:
                reply = self.t.control_in(0xC1, 0x01, self.type_mask, index, 1)
            except Exception as e:
                log('type check on interface %d: %s' % (index, e))
                continue
            log('type check on interface %d: %s' % (index, reply.hex()))
            if reply[:1] == b'\x00':
                self.t.control_out(0x41, 0x01, 0, index, bytes([ACC_TYPE_CAM, 0, 0, 0, 0, 0, 0, 0]))
                return index
        raise SystemExit('the PSP rejected the camera type check on every interface; '
                         'is a camera program running (sceUsbActivate(0x282))?')

    def handle(self, msg):
        if len(msg) < 4:
            return
        kind, cmd, n = struct.unpack_from('<HBB', msg)
        payload = msg[4:4 + n]
        log('cmd type %d 0x%02X %s %s' % (kind, cmd, CMD_NAMES.get(cmd, '?'), payload.hex()))
        if cmd == 0x01 and kind == 2 and len(payload) >= 32:
            self.mode = parse_start(payload)
            log('start: %dx%d at %s fps, frames up to %d bytes' % (
                *self.mode['size'], self.mode['fps'], self.mode['max_frame']))
            self.source.start(self.mode['size'], self.mode['fps'])
        elif cmd == 0x02:
            log('stop')
            self.mode = None
            self.source.stop()
        if cmd in QUERIES:
            if cmd == 0x09:
                data = struct.pack('<I', self.version)
            elif cmd == 0x2B:
                data = struct.pack('<I', self.status)
            else:
                data = bytes(4)
            self.t.reply(cmd, data)

    def send_frame(self, jpeg):
        frame = wrap_frame(jpeg)
        if len(frame) > self.mode['max_frame']:
            self.dropped += 1
            if self.dropped % 30 == 1:
                log('frame of %d bytes exceeds the %d the PSP allows; raise --quality' % (
                    len(frame), self.mode['max_frame']))
            return
        self.t.write_video(frame)
        self.sent += 1
        time.sleep(0.002)  # leave a gap so the next frame starts a new transfer on the PSP

    def run(self, seconds=None):
        self.authenticate()
        start = time.monotonic()
        while seconds is None or time.monotonic() - start < seconds:
            msg = self.t.read_message(5)
            if msg:
                self.handle(msg)
                continue
            if self.mode:
                jpeg = self.source.get(0.02)
                if jpeg:
                    self.send_frame(jpeg)
        self.source.stop()


def self_test(args):
    psp = SimulatedPsp()
    emu = CamEmulator(psp, FfmpegSource(['-re', '-f', 'lavfi', '-i', 'testsrc2=size=640x480:rate=30'], args.quality))
    emu.run(seconds=2.0)
    print('replies', {hex(k): v.hex() for k, v in psp.replies.items()})
    print('frames sent', emu.sent, 'assembled', len(psp.frames), 'dropped (too large)', emu.dropped)
    ok = psp.replies.get(0x09, b'')[:2] == b'\x00\x01' and 0x2B in psp.replies and len(psp.frames) >= 10
    if psp.frames:
        probe = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'stream=width,height,pix_fmt',
                                '-of', 'csv=p=0', '-f', 'mjpeg', '-'], input=psp.frames[-1],
                               capture_output=True)
        decoded = probe.stdout.decode().strip()
        print('last frame', len(psp.frames[-1]), 'bytes, decodes as', decoded)
        ok &= decoded.startswith('480,272')
    print('self-test', 'passed' if ok else 'FAILED')
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--input', default='-re -f lavfi -i testsrc2=size=640x480:rate=30',
                    help='ffmpeg input arguments, e.g. "-re -i clip.mp4" or "-f v4l2 -i /dev/video0" '
                         '(default: a test pattern)')
    ap.add_argument('--quality', type=int, default=6, help='ffmpeg -q:v for the JPEG frames (2 best .. 31)')
    ap.add_argument('--version', type=lambda s: int(s, 0), default=0x0100,
                    help='camera firmware version reported to the PSP (default 0x0100; >= 0x500 selects '
                         'a frame format this emulator does not produce)')
    ap.add_argument('--status', type=lambda s: int(s, 0), default=0,
                    help='status word for command 0x2B; bit 16 is the lens-direction bit')
    ap.add_argument('--reply-interface', type=int, help='wIndex for replies (default: the bulk interface)')
    ap.add_argument('--seconds', type=float)
    ap.add_argument('--bus', type=int)
    ap.add_argument('--address', type=int)
    ap.add_argument('--self-test', action='store_true', help='run against a simulated PSP; no hardware needed')
    args = ap.parse_args()
    if args.self_test:
        return self_test(args)
    emu = CamEmulator(UsbTransport(args.bus, args.address, args.reply_interface),
                      FfmpegSource(shlex.split(args.input), args.quality),
                      version=args.version, status=args.status)
    try:
        emu.run(args.seconds)
    except KeyboardInterrupt:
        emu.source.stop()
    return 0


if __name__ == '__main__':
    sys.exit(main())
