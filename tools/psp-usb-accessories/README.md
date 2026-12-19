# PSP accessory emulators: GPS (PSP-290) and camera (PSP-300)

These tools make a computer act as a PSP accessory, so a stock PSP receives a position or
video you choose. They are built from the static analysis in
[`docs/psp-usb-accessories-661.md`](../../docs/psp-usb-accessories-661.md), sections 4
and 5.

**Status:** both emulators pass self-tests against simulated PSPs, and both test programs
build with the PSPSDK. None of them has been run on a real PSP yet. Report what you see; the
items marked [needs HW] in the document are the likely points of failure.

| File | Purpose |
| --- | --- |
| `sirf.py` | SiRF binary frames: builders for output messages 2, 4, 11, 12 and 41, a frame parser, and `DriverModel`, a model of how `usbgps.prx` 6.61 decodes them into `sceUsbGpsGetData` results |
| `gps_emu.py` | The emulator (pyusb), plus `--self-test` against a simulated PSP |
| `cam_emu.py` | The camera emulator: video from any FFmpeg input, plus `--self-test` |
| `test_sirf.py`, `test_cam.py` | Host tests: `python3 -m unittest test_sirf test_cam` |
| `gps-probe/` | PSP homebrew that starts the GPS driver stack and prints `sceUsbGpsGetData` on screen and to `gps-probe.log` |
| `cam-probe/` | PSP homebrew that starts the camera at 480×272, 30 fps, shows the video and logs frame sizes to `cam-probe.log` (first frame saved as `cam-probe.jpg`) |

## GPS: how it works

The PSP is always the USB device, and the accessory is the USB host. The emulator:

1. Finds the PSP by VID `054C` and PID `0283` (GPS mode) or `0251`.
2. Sends the type check (vendor request `0xC1/0x01`, `wValue = 4`) to each interface
   until one answers `0x00`, then sends the 8-byte info block (`0x41/0x01`).
3. Reads the interrupt IN endpoint:
   - open and close start and stop the stream;
   - type-3 data is SiRF commands from the driver. Each one gets message 11 (ack), except
     Poll Ephemeris (`0x93`), which gets message 12 (nack) because the emulator has no
     ephemeris to return.
4. While open, writes messages 2, 4 and 41 once a second on the first bulk OUT endpoint of
   the GPS interface, split into `wMaxPacketSize` packets. The driver restarts USB if
   the stream stops, so the emulator keeps it running.

The info version byte decides whether `usbgps` also waits for a packet on the second
bulk OUT endpoint after each command. The default version `0x10` does not need one;
`--version 0x16` or `--completion` sends it.

## GPS: running

Host side: Python 3 with `pyusb` and libusb. On Linux, run as root or add a udev rule for
`054c:0283`.

```bash
python3 -m pip install pyusb
```

```bash
python3 gps_emu.py --self-test
```

Build the PSP program with the PSPSDK (`PSPDEV` set, `$PSPDEV/bin` on `PATH`), then
copy `EBOOT.PBP` to `ms0:/PSP/GAME/GPSPROBE/`:

```bash
make -C gps-probe
```

Start `GPS probe` on the PSP and connect its USB port to the computer. When the screen
shows `sceUsbActivate(0x283)`, start the emulator:

```bash
python3 gps_emu.py --lat 35.681236 --lon 139.767125 --speed 30 --course 90 -v
```

The PSP should show `auth 0x00000000`, then `sceUsbGpsOpen`, then the position moving
east at 30 km/h. Press START on the PSP to exit.

Other options:

- `--track route.csv` replays rows of `lat,lon[,alt,speed,course]`, one per second.
- `--dgps` reports a differential fix.
- `--hdop`, `--alt`, `--stream-always`, `--seconds`, `--bus` and `--address` are also
  available.

The same steps work with a game that supports the GPS accessory, in place of
`gps-probe`.

## GPS: things to check on hardware

- Which interface accepts the type check. The emulator tries every interface.
- Whether the USB bus driver renumbers the GPS endpoints in composite mode. The emulator
  takes the first class-`0xFF` interface with two bulk OUT endpoints.
- Whether `sceUsbGpsOpen` needs the completion packets (`--completion`).
- The second bus flag the type check depends on (document section 3.3). If every
  interface answers `0x01`, this flag is the first suspect.

## Camera: how it works

1. Finds the PSP by VID `054C` and PID `0282` (camera mode) or `0251`, and passes the type
   check with `wValue = 2`.
2. Answers the driver's queries with vendor control request `0x41/0x09`, with `wValue`
   set to the command:
   - status `0x2B` gets 0, or `--status`;
   - version `0x09` gets `0x0100`. Versions below `0x500` select the frame format the
     emulator produces.
3. On start (command `0x01`), reads the resolution, frame rate and maximum frame size
   from the 32-byte block. It then starts FFmpeg to scale the input to that size and
   encode it as 4:2:2 JPEG, the format of the real camera.
4. Sends each JPEG on the isochronous endpoint:
   - a comment segment right after SOI holds the frame's total size as u32 LE;
   - one padding byte is added when the size would be a multiple of 896, so the frame
     always ends with a short packet.

   Frames larger than the game allows are skipped; lower the quality with
   `--quality` (FFmpeg `-q:v`, 2 = best, 31 = smallest) if that happens.

## Camera: running

FFmpeg must be on `PATH`. Build the PSP program and copy `EBOOT.PBP` to
`ms0:/PSP/GAME/CAMPROBE/`:

```bash
make -C cam-probe
```

Start `Camera probe` on the PSP, connect it, and run one of:

```bash
python3 cam_emu.py
```

```bash
python3 cam_emu.py --input "-re -i clip.mp4"
```

```bash
python3 cam_emu.py --input "-f v4l2 -i /dev/video0"
```

The first one sends a test pattern. `--input` takes any FFmpeg input arguments; use `-re`
for files so they play in real time. The PSP should show the video and write
`cam-probe.log`. Games that support the camera work the same way.

Full-speed isochronous transfer carries at most 896 bytes per millisecond (about
875 KB/s). At 480×272 and 30 fps that allows about 29 KB per frame, a little under the
32 KB the probe allows.

## Camera: things to check on hardware

- Which interface `wIndex` the `0x41/0x09` replies must name. The default is the
  camera's bulk interface; `--reply-interface` overrides it.
- Whether a short isochronous packet completes the PSP's 1,792-byte transfer, as the
  driver's frame-end logic assumes. The emulator leaves 2 ms between frames to be safe.
- Whether the game's JPEG decoder accepts the frames. They are baseline 4:2:2 JPEG with
  a comment segment.
