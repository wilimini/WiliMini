# PSP-290 GPS emulator

These tools make a computer act as the PSP's GPS accessory (PSP-290), so a stock PSP
receives a position you choose. They are built from the static analysis in
[`docs/psp-usb-accessories-661.md`](../../docs/psp-usb-accessories-661.md), section 4.

**Status:** the emulator passes a self-test against a simulated PSP, and the test program
builds with the PSPSDK. Neither has been run on a real PSP yet. Report what you see; the
items marked [needs HW] in the document are the likely points of failure.

| File | Purpose |
| --- | --- |
| `sirf.py` | SiRF binary frames: builders for output messages 2, 4, 11, 12 and 41, a frame parser, and `DriverModel`, a model of how `usbgps.prx` 6.61 decodes them into `sceUsbGpsGetData` results |
| `gps_emu.py` | The emulator (pyusb), plus `--self-test` against a simulated PSP |
| `test_sirf.py` | Host tests: `python3 -m unittest test_sirf` |
| `gps-probe/` | PSP homebrew that starts the GPS driver stack and prints `sceUsbGpsGetData` on screen and to `gps-probe.log` |

## How it works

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

## Running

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

## Things to check on hardware

- Which interface accepts the type check. The emulator tries every interface.
- Whether the USB bus driver renumbers the GPS endpoints in composite mode. The emulator
  takes the first class-`0xFF` interface with two bulk OUT endpoints.
- Whether `sceUsbGpsOpen` needs the completion packets (`--completion`).
- The second bus flag the type check depends on (document section 3.3). If every
  interface answers `0x01`, this flag is the first suspect.
