#!/usr/bin/env python3
"""Emulate a PSP-290 GPS receiver over USB, as the USB host the PSP expects.

The PSP is always a USB device. A real PSP-290 is a small USB host that
enumerates the PSP, passes the accessory type check, and then exchanges data
with ``usbgps.prx``:

* PSP -> GPS: 4-byte-header messages on interrupt IN endpoint 0x81
  (``[u16 LE type=4][u8 cmd][u8 len][payload]``); cmd 3 carries SiRF binary
  commands for the receiver.
* GPS -> PSP: the receiver's SiRF binary output stream on the GPS
  interface's first bulk OUT endpoint, and (receivers with info version
  >= 0x16 only) a completion packet on the second bulk OUT endpoint.

This script does the same from a Linux or macOS host with a USB port and
pyusb. The PSP side runs a normal GPS program, such as ``gps-probe``; see
README.md for how to start it. The protocol comes from static analysis of
firmware 6.61 (docs/psp-usb-accessories-661.md). It has not been tested
against a real PSP.

``--self-test`` runs the whole exchange against a simulated PSP instead.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import math
import struct
import sys
import time
from dataclasses import replace

import sirf

SONY_VID = 0x054C
GPS_PIDS = (0x0283, 0x0251)  # GPS accessory mode; PSPLink/debug descriptor
ACC_TYPE_GPS = 4

CMD_OPEN, CMD_CLOSE, CMD_DATA, CMD_UART = 1, 2, 3, 4


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, file=sys.stderr, flush=True)


# ------------------------------------------------------------------ transports

class UsbTransport:
    """A PSP attached to this host, reached with pyusb."""

    def __init__(self, bus=None, address=None):
        import usb.core
        import usb.util
        self.usb = usb

        def match(d):
            return (d.idVendor == SONY_VID and d.idProduct in GPS_PIDS
                    and (bus is None or d.bus == bus) and (address is None or d.address == address))
        dev = usb.core.find(custom_match=match)
        if dev is None:
            raise SystemExit('no PSP in GPS mode found (VID 054C, PID 0283 or 0251)')
        self.dev = dev
        log('PSP %04x:%04x on bus %s address %s' % (dev.idVendor, dev.idProduct, dev.bus, dev.address))
        try:
            dev.set_configuration()
        except usb.core.USBError as e:  # already configured is fine
            log('set_configuration:', e)
        cfg = dev.get_active_configuration()
        self.interfaces = []
        self.intr_in = None
        bulk_out = []
        for intf in cfg:
            self.interfaces.append(intf.bInterfaceNumber)
            eps = list(intf)
            outs = [e for e in eps if usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT
                    and usb.util.endpoint_type(e.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK]
            for e in eps:
                if (usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN
                        and usb.util.endpoint_type(e.bmAttributes) == usb.util.ENDPOINT_TYPE_INTR
                        and self.intr_in is None):
                    self.intr_in = e
            if intf.bInterfaceClass == 0xFF and len(outs) >= 2 and not bulk_out:
                bulk_out = outs
            log('  interface %d class %02x endpoints %s' % (
                intf.bInterfaceNumber, intf.bInterfaceClass,
                ' '.join('%02x' % e.bEndpointAddress for e in eps)))
            try:
                if dev.is_kernel_driver_active(intf.bInterfaceNumber):
                    dev.detach_kernel_driver(intf.bInterfaceNumber)
            except (NotImplementedError, usb.core.USBError):
                pass
        if self.intr_in is None or len(bulk_out) < 2:
            raise SystemExit('PSP descriptors lack the interrupt IN endpoint or the GPS bulk OUT pair')
        self.data_ep, self.ack_ep = bulk_out[0], bulk_out[1]
        self.max_packet = self.data_ep.wMaxPacketSize
        log('interrupt IN %02x, data OUT %02x, completion OUT %02x, packet %d' % (
            self.intr_in.bEndpointAddress, self.data_ep.bEndpointAddress,
            self.ack_ep.bEndpointAddress, self.max_packet))

    def control_in(self, req_type, req, value, index, length):
        return bytes(self.dev.ctrl_transfer(req_type, req, value, index, length, timeout=1000))

    def control_out(self, req_type, req, value, index, data):
        self.dev.ctrl_transfer(req_type, req, value, index, data, timeout=1000)

    def read_message(self, timeout_ms):
        try:
            return bytes(self.intr_in.read(64, timeout=timeout_ms))
        except self.usb.core.USBTimeoutError:
            return None

    def write_data(self, data):
        self.data_ep.write(data, timeout=1000)

    def write_completion(self, data):
        self.ack_ep.write(data, timeout=1000)


class SimulatedPsp:
    """Enough of usbacc.prx + usbgps.prx to exercise the emulator without hardware.

    It accepts the type check only for the GPS bit on its accessory interface,
    stores the info block, sends an open, a UART setup and a SiRF command split
    into interrupt messages the way usbgps does, and decodes everything that
    arrives on the data endpoint with ``sirf.DriverModel``.
    """

    ACC_INTERFACE = 1

    def __init__(self, max_packet=64):
        self.interfaces = [0, 1]
        self.max_packet = max_packet
        self.authenticated = False
        self.info = None
        self.model = sirf.DriverModel()
        self.completions = 0
        self.pending = []
        self._queue_message(CMD_OPEN, b'')
        self._queue_message(CMD_UART, bytes([0x0C, 0, 0, 0, 0, 0, 0, 0x40]))
        self.send_sirf(bytes([0xA6, 0x00, 0x09, 0x00, 0, 0, 0, 0]))  # message 9 off
        self.send_sirf(bytes([0x93, 0x00]))                          # poll ephemeris

    def _queue_message(self, cmd, payload):
        self.pending.append(struct.pack('<HBB', ACC_TYPE_GPS, cmd, len(payload)) + payload)

    def send_sirf(self, payload):
        data = sirf.frame(payload)
        while data:
            chunk, data = data[:59], data[59:]
            self._queue_message(CMD_DATA, bytes([1 if len(data) >= 60 else 0]) + chunk)

    def control_in(self, req_type, req, value, index, length):
        assert (req_type, req) == (0xC1, 0x01)
        ok = index == self.ACC_INTERFACE and value == ACC_TYPE_GPS
        self.authenticated |= ok
        return bytes([0 if ok else 1])

    def control_out(self, req_type, req, value, index, data):
        assert (req_type, req) == (0x41, 0x01) and self.authenticated
        self.info = bytes(data[:8])

    def read_message(self, timeout_ms):
        if self.pending:
            return self.pending.pop(0)
        time.sleep(timeout_ms / 1000.0)
        return None

    def write_data(self, data):
        assert len(data) <= self.max_packet
        self.model.feed(data)

    def write_completion(self, data):
        self.completions += 1


# ------------------------------------------------------------------ fixes

def load_track(path):
    """CSV rows: lat,lon[,alt_m[,speed_kmh[,course_deg]]]; one row per second, '#' comments."""
    rows = []
    with open(path, newline='') as f:
        for r in csv.reader(f):
            if not r or r[0].lstrip().startswith('#'):
                continue
            v = [float(x) for x in r] + [None] * 3
            rows.append(v[:5])
    if not rows:
        raise SystemExit('track %s is empty' % path)
    return rows


def advance(fix, seconds):
    """Dead-reckon along the current course at the current speed (spherical earth)."""
    d = fix.speed_kmh / 3.6 * seconds / 6371000.0
    if d == 0:
        return fix
    la, lo, c = math.radians(fix.lat), math.radians(fix.lon), math.radians(fix.course)
    la2 = math.asin(math.sin(la) * math.cos(d) + math.cos(la) * math.sin(d) * math.cos(c))
    lo2 = lo + math.atan2(math.sin(c) * math.sin(d) * math.cos(la), math.cos(d) - math.sin(la) * math.sin(la2))
    lon = (math.degrees(lo2) + 540) % 360 - 180
    return replace(fix, lat=math.degrees(la2), lon=lon)


class FixSource:
    def __init__(self, args):
        self.base = sirf.Fix(args.lat, args.lon, args.alt, args.speed, args.course, args.hdop,
                             dgps=args.dgps, satellites=sirf.default_constellation())
        self.track = load_track(args.track) if args.track else None
        self.index = 0

    def next(self):
        now = dt.datetime.now(dt.timezone.utc)
        if self.track:
            lat, lon, alt, spd, crs = self.track[self.index % len(self.track)]
            self.index += 1
            self.base = replace(self.base, lat=lat, lon=lon,
                                alt=self.base.alt if alt is None else alt,
                                speed_kmh=self.base.speed_kmh if spd is None else spd,
                                course=self.base.course if crs is None else crs)
        else:
            if self.index:
                self.base = advance(self.base, 1.0)
            self.index += 1
        return replace(self.base, utc=now)


# ------------------------------------------------------------------ emulator

class GpsEmulator:
    def __init__(self, transport, fixes, version=0x10, completion=None, nack=(0x93,),
                 stream_always=False, verbose=False):
        self.t = transport
        self.fixes = fixes
        self.version = version
        # usbgps waits for a completion packet after each command only when the
        # info version it read at attach time is >= 0x16.
        self.completion = version >= 0x16 if completion is None else completion
        self.nack = set(nack)
        self.streaming = stream_always
        self.verbose = verbose
        self.parser = sirf.FrameParser()
        self.commands = []

    def authenticate(self):
        for index in self.t.interfaces:
            try:
                reply = self.t.control_in(0xC1, 0x01, ACC_TYPE_GPS, index, 1)
            except Exception as e:  # a stall on the wrong interface is expected
                log('type check on interface %d: %s' % (index, e))
                continue
            log('type check on interface %d: %s' % (index, reply.hex()))
            if reply[:1] == b'\x00':
                info = bytes([ACC_TYPE_GPS, 0, 0, self.version, 0, 0, 0, 0])
                self.t.control_out(0x41, 0x01, 0, index, info)
                log('accepted as GPS; info %s' % info.hex())
                return index
        raise SystemExit('the PSP rejected the GPS type check on every interface; '
                         'is a GPS program running (sceUsbActivate(0x283))?')

    def send_stream(self, data):
        n = self.t.max_packet
        for i in range(0, len(data), n):
            self.t.write_data(data[i:i + n])

    def handle(self, msg):
        if len(msg) < 4:
            return
        kind, cmd, n = struct.unpack_from('<HBB', msg)
        payload = msg[4:4 + n]
        if kind != ACC_TYPE_GPS:
            log('ignoring message for accessory type %d' % kind)
            return
        if cmd == CMD_OPEN:
            log('PSP opened the receiver')
            self.streaming = True
        elif cmd == CMD_CLOSE:
            log('PSP closed the receiver')
            self.streaming = False
        elif cmd == CMD_UART:
            log('UART setup %s (%s baud)' % (payload.hex(), '115200' if payload[:1] == b'\x0c' else 'other'))
        elif cmd == CMD_DATA and payload:
            for command in self.parser.feed(payload[1:]):
                self.on_command(command)
            if self.completion:
                self.t.write_completion(b'\x00')
        else:
            log('unknown command %d: %s' % (cmd, payload.hex()))

    def on_command(self, p):
        mid = p[0]
        self.commands.append(p)
        reply = sirf.msg12_nack(mid) if mid in self.nack else sirf.msg11_ack(mid)
        log('SiRF command 0x%02X %s (%d bytes) -> %s' % (
            mid, sirf.CMD_NAMES.get(mid, '?'), len(p), 'nack' if mid in self.nack else 'ack'))
        if self.verbose:
            log('  ', p.hex())
        self.send_stream(sirf.frame(reply))

    def run(self, seconds=None):
        self.authenticate()
        start = time.monotonic()
        next_fix = start
        while seconds is None or time.monotonic() - start < seconds:
            msg = self.t.read_message(50)
            if msg:
                self.handle(msg)
                continue
            now = time.monotonic()
            if self.streaming and now >= next_fix:
                fix = self.fixes.next()
                self.send_stream(sirf.fix_frames(fix))
                if self.verbose:
                    log('fix %.6f %.6f %.1f m %.1f km/h %.1f deg' % (
                        fix.lat, fix.lon, fix.alt, fix.speed_kmh, fix.course))
                next_fix = max(next_fix + 1.0, now)


def self_test(args):
    psp = SimulatedPsp()
    emu = GpsEmulator(psp, FixSource(args), version=args.version, completion=args.completion)
    emu.run(seconds=2.5)
    pos = psp.model.position()
    sats = psp.model.satellites()
    acks = psp.model.acks
    print('info', psp.info.hex(), 'acks', acks, 'completions', psp.completions)
    print('position', pos)
    print('satellites', len(sats), 'used', sum(s['used'] for s in sats))
    ok = (psp.info[0] == ACC_TYPE_GPS and (11, 0xA6) in acks and (12, 0x93) in acks
          and pos['mode'] == 2 and abs(pos['lat'] - args.lat) < 0.01 and abs(pos['lon'] - args.lon) < 0.01)
    print('self-test', 'passed' if ok else 'FAILED')
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--lat', type=float, default=35.681236)
    ap.add_argument('--lon', type=float, default=139.767125)
    ap.add_argument('--alt', type=float, default=40.0, help='metres above mean sea level')
    ap.add_argument('--speed', type=float, default=0.0, help='km/h; the position moves along --course')
    ap.add_argument('--course', type=float, default=0.0, help='degrees from true north')
    ap.add_argument('--hdop', type=float, default=1.0)
    ap.add_argument('--dgps', action='store_true', help='report a differential fix (quality 2)')
    ap.add_argument('--track', help='CSV of lat,lon[,alt,speed,course], one row per second, looped')
    ap.add_argument('--version', type=lambda s: int(s, 0), default=0x10,
                    help='info version byte (default 0x10; >= 0x16 makes usbgps expect completions)')
    ap.add_argument('--completion', action=argparse.BooleanOptionalAction, default=None,
                    help='send a completion packet after each command (default: from --version)')
    ap.add_argument('--stream-always', action='store_true', help='stream fixes before the PSP opens the receiver')
    ap.add_argument('--seconds', type=float, help='stop after this many seconds')
    ap.add_argument('--bus', type=int)
    ap.add_argument('--address', type=int)
    ap.add_argument('-v', '--verbose', action='store_true')
    ap.add_argument('--self-test', action='store_true', help='run against a simulated PSP; no hardware needed')
    args = ap.parse_args()
    if args.self_test:
        return self_test(args)
    emu = GpsEmulator(UsbTransport(args.bus, args.address), FixSource(args), version=args.version,
                      completion=args.completion, stream_always=args.stream_always, verbose=args.verbose)
    try:
        emu.run(args.seconds)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == '__main__':
    sys.exit(main())
