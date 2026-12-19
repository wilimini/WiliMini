# PSP 6.61 USB accessory protocols: camera, GPS, microphone and TV tuners

Static analysis of the USB accessory drivers in the official PSP 6.61 firmware. It covers:

- the Go!Cam / Chotto Shot camera (PSP-300);
- the GPS receiver (PSP-290);
- the camera's and the headset's microphone;
- the 1seg ISDB-T tuner (PSP-S310);
- the Korean T-DMB tuner.

It answers what each device puts on the wire and how the PSP talks to it. It does not
cover the higher-level apps (`camera_plugin`, `oneseg_*`) beyond the IDs they pass
to the bus driver.

Everything here is **static analysis only**. No accessory, PSP or emulator was run for
this document. Tags as in the other firmware notes:

- **[static]**: read directly from Sony code or data at the given module offset;
- **[inferred]**: follows from static evidence, but the hardware behaviour is not proven;
- **[needs HW]**: needs a capture or a device run before relying on it.

Offsets are module-relative after loading at base 0 (text segment at 0, data segment at
the ELF's second `p_vaddr`), as printed by `tools/me-firmware-re/prxdis.py`.

## 1. Inputs and method

| Module (`flash0:/kd/`) | Size (B) | SHA-256 (prefix) | Module name |
| --- | --- | --- | --- |
| `usb.prx` | 43,402 | `264b912a80f6abab` | `sceUSB_Driver` (bus driver) |
| `usbacc.prx` | 3,884 | `b8dee920b3287d4d` | `sceUSB_Acc_Driver` |
| `usbgps.prx` | 25,176 | `7c757f62cc3a1a01` | `sceUSBGps_Driver` |
| `usbcam.prx` | 41,484 | `4d7e3b452b78dbea` | `sceUSBCam_Driver` |
| `usbmic.prx` | 8,204 | `43e601f6470835e2` | `sceUSBMic_Driver` |
| `usb1seg.prx` | 23,542 | `1d956e995726cf05` | `sceUSB1Seg_Driver` |
| `usbdmb.prx` | 22,284 | `babd1229eae1ce91` | `sceUSBDmb_Driver` |

- **Source:** decrypted from the same 6.61 updater as `docs/me-firmware-661-avc-analysis.md`
  (SHA-256 `dc23a6da…f552`, `pspdecrypt -A`).
- **Imports/exports:** named with the psplibdoc NID lists up to 5.00 (see
  `tools/me-firmware-re/README.md`).
- **Relocations:** these modules use the compressed `0x700000A1` format. `prxdis.py`
  decodes it, so pointers into the data segment resolve to real offsets.

## 2. The one fact that shapes everything: the PSP is the USB *device*

The PSP's USB controller is device-only. **[static]** Every driver here registers through
`sceUsbbdRegister` (the PSPSDK `struct UsbDriver`) and moves data with
`sceUsbbdReqSend`/`sceUsbbdReqRecv`. No driver contains any host-side code.

So every accessory is a small **USB host**: the camera, GPS and tuner each enumerate the
PSP, configure it and drive the transfers. Two consequences follow:

- Data that flows *into* the PSP (video, GPS sentences, TV streams, mic audio) uses **OUT**
  endpoints, from the accessory's point of view as host.
- The PSP can only send through **IN** endpoints that the accessory polls.
- An ordinary webcam, GPS mouse or USB tuner cannot be plugged into a PSP. A computer or
  microcontroller acting as USB host *can* play the accessory's role.

## 3. Shared layer: the accessory base driver (`usbacc.prx`)

All accessory drivers sit on `USBAccBaseDriver`. It is registered once and combined by the
bus driver with whichever device driver is active, giving a composite configuration.

### 3.1 Descriptors **[static]**

| Item | Value | Source |
| --- | --- | --- |
| Driver name | `USBAccBaseDriver` | `usbacc 0xb64` |
| String descriptor | `"USB Accessory"` | `usbacc 0xc20` |
| Interface | class `0xFF`, 1 endpoint | template `usbacc 0xbbc` |
| Endpoint | `0x81`, **interrupt IN**, `wMaxPacketSize` 64 | template `0xbec`, patched by `0x670` |
| `bInterval` | 7 at high speed (8 ms), 8 at full speed | `0x670` |
| `bMaxPacketSize0` | 64 | `0x670` |

The device descriptor is completed by the bus driver (`usb.prx 0x1544`). **[static]**

| Field | Value |
| --- | --- |
| `idVendor` | `0x054C` (Sony). ID storage key `0x41` overrides it when present. |
| `idProduct` | the argument to `sceUsbActivate(pid)` |
| Manufacturer / product strings | ID storage keys `0x41`/`0x44` |
| `iSerialNumber` | the console's **OpenPSID**, printed as hex (`usb.prx 0x174c`) |

| PID | User | Evidence |
| --- | --- | --- |
| `0x282` | camera | PSPSDK `PSP_USBCAM_PID` |
| `0x283` | GPS | PSPSDK `PSP_USBGPS_PID` |
| `0x2CA` | 1seg tuner | `oneseg_plugin.prx 0x37b54` **[static]** |
| `0x25B` | Skype audio | `skype_ve.prx 0x8538` **[static]** |

In a debug mode (bit 0 of `usb.prx` flag `0x9ebc`, set from a config string), the driver
named `USBGps_Driver` is renamed `USBGpsDebug_Driver` and the PID is forced to `0x251`
(`usb.prx 0x8e70`/`0x8dec`). **[static]**

### 3.2 Accessory types

Each device driver calls `sceUsbAccRegisterType(mask)` (`usbacc 0x4ac`), which ORs its bit into a 16-bit mask:

| Bit | Driver | Source |
| --- | --- | --- |
| `0x0001` | microphone (`USBCamMicDriver` in `usbcam.prx`, and `usbmic.prx`) | `usbcam 0xe58`, `usbmic 0x8dc` |
| `0x0002` | camera (`USBCamDriver`) | `usbcam 0xb28` |
| `0x0004` | GPS (`USBGps_Driver`) | `usbgps 0x2360` |
| `0x0008` | 1seg (`USB1SegDriver`) and T-DMB (`USBDmbDriver`) | `usb1seg 0x176c`, `usbdmb 0x1594` |

### 3.3 "Authentication": two vendor control requests **[static]**

The base driver's control handler (`usbacc 0x1dc`) accepts only two requests, both
vendor-type and addressed to the interface. They are matched against the table at
`usbacc 0xc0c`:

| `bmRequestType` | `bRequest` | Direction | Meaning |
| --- | --- | --- | --- |
| `0xC1` | `0x01` | PSP → accessory, 1 byte | **Type check.** `wValue` is the accessory's type mask. The PSP answers `0x00` if every bit it has registered is present in `wValue`, else `0x01`. On `0x00` it calls `sceUsbBus_driver_FBA2072B`, which sets the "accessory authenticated" flag (`usb.prx 0x9e50`). |
| `0x41` | `0x01` | accessory → PSP, up to 64 bytes | **Accessory info.** The first 8 bytes of the data stage are stored (`usbacc 0x5b4`) and returned by `sceUsbAccGetInfo`. |

There is **no cryptography**: the accessory only has to echo the right type bits.

- The `0xC1` request also requires a second bus-driver flag (`usb.prx 0x9e4c`, read by
  `sceUsbBus_driver_48CCE3C1`), set by a power-path routine. Its exact trigger is
  **[inferred]** to be the accessory power state.
- Until the type check passes, `sceUsbAccGetAuthStat` and `sceUsbAccGetInfo` return
  `0x80243701` (`PSP_USBACC_ERROR_NOT_AUTHENTICATED`).
- Every device driver checks `sceUsbAccGetAuthStat` before it sends commands (for example
  `usbcam 0x55f0`).

### 3.4 Command messages on the interrupt endpoint **[static]**

`sceUsbAcc_internal_2A100C1F` (`usbacc 0x154`) queues one message on endpoint `0x81`. It
sends `payload_len + 4` bytes, and the payload length must be below 61:

```
offset 0  u16 LE  accessory type (1 mic, 2 camera, 4 GPS, 8 tuner; the camera also uses 3)
offset 2  u8      command
offset 3  u8      payload length n (0..60)
offset 4  u8[n]   payload
```

This is the only PSP→accessory channel for every device in this document. Replies and data
come back on each device's own OUT endpoints.

## 4. GPS receiver (`usbgps.prx`, PSP-290)

### 4.1 Descriptors **[static]**

- **Driver:** `USBGps_Driver` with 3 endpoints. The string descriptor is `"USB GPS"`.
- **Interface:** class `0xFF` with two **bulk OUT** endpoints, `0x01` and `0x02`. Their
  `wMaxPacketSize` is 512 at high speed and 64 at full speed (template `usbgps 0x56c0`,
  patched by `0x2e38`).
- **Endpoint roles:**
  - **EP1** carries the receiver's serial byte stream. Its completion handler (`0x2c28`)
    appends each packet to a 1 KiB receive ring.
  - **EP2** only signals that a PSP command has completed (its completion handler at
    `0x2d04` sets event bit 2).

### 4.2 The accessory is a serial tunnel **[static]**

The GPS driver treats the accessory as a UART bridge to a GPS chipset. It sends three
message kinds on the interrupt endpoint (type `0x0004`):

| Command | Payload | Meaning | Source |
| --- | --- | --- | --- |
| `0x01` | none | open / start streaming | `0x2590` |
| `0x02` | none | close / stop | `0x2684` |
| `0x03` | `more(1)` + up to 59 data bytes | **serial data to the chipset**. `more` = 1 while at least 60 bytes are still queued. | `0x2d54` |
| `0x04` | 8 bytes `{0x0B or 0x0C, 0,0,0,0,0,0, 0x40}` | UART setup. `0x0C` is sent when the requested baud is 115,200; the driver knows 4,800, 9,600, 38,400 and 115,200. | `0x24c0` |

The exact bit meanings of the `0x04` payload are **[inferred]**.

### 4.3 The chipset speaks SiRF binary **[static]**

All commands the driver writes through the tunnel are **SiRF binary** frames:

```
A0 A2 | len(u16 BE) | payload | checksum(u16 BE, 15-bit sum of payload) | B0 B3
```

The frame builder is at `0x4b60`, and the fixed frames are in the table at `0x5784`. This
identifies the PSP-290's receiver as a SiRF-based design. **[inferred]**

SiRF input messages used:

| ID | SiRF name | Driver use |
| --- | --- | --- |
| `0x80` (128) | Initialize Data Source | `sceUsbGpsReset(type)`: reset config `0x84`, `0x82`, `0xC0` or `0xC1`, with ECEF position and RTC time for the warm case (`0x35d0`). `sceUsbGpsResetInitialPosition`. |
| `0x8F` (143) | Static Navigation | `sceUsbGpsSetStaticNavMode` (frames `…8F 01…`/`…8F 00…` at `0x57e8`/`0x57f4`) |
| `0x93` (147) | Poll Ephemeris | `sceUsbGpsSaveInitData` |
| `0x95` (149) | Set Ephemeris (91-byte payload) | restoring saved init data (`0x4480`) |
| `0x97` (151) | Set TricklePower Parameters | `sceUsbGpsSetPowerSaveMode` (17-byte frame built at `0x4d3c`) |
| `0xA6` (166) | Set Message Rate | turns off output messages 9, 7, 27 and 13 (4 frames at `0x57a8`) |
| `0xA7` (167) | Set Low Power Acquisition Parameters | fixed frame at `0x5790` |

After each command the driver waits up to 10 s for SiRF output message 11 (Command
Acknowledgment) or 12 (Command Negative Acknowledgment) whose second byte is the command
ID (`0x49d8`). Message 11 returns 0 and message 12 returns −1.

SiRF output messages parsed. A background thread reads 128 bytes at a time from the EP1
ring (`0x389c`, loop at `0xdf8`), runs the frame parser (`0x4138`, jump table at `0x5800`;
frames with length ≥ `0x400` are dropped) and dispatches on the message ID (`0x39a4`):

| ID | SiRF name | Parser | Used for |
| --- | --- | --- | --- |
| 41 | Geodetic Navigation Data (91-byte payload) | `0x4540` | UTC date and time, latitude and longitude (×1e-7°), altitude MSL (cm), speed over ground (cm/s, converted to km/h), course (°×100), HDOP (×5) |
| 2 | Measured Navigation Data (41-byte payload) | `0x4758` | mode 1 (fix type and the DGPS bit), the PRNs used in the fix; ECEF X/Y/Z is stored for a valid fix, probably for the `ecef` section of the saved init data **[inferred]** |
| 4 | Measured Tracker Data (188-byte payload) | `0x48d4` | per channel: SV ID, azimuth (byte×3/2), elevation (byte/2) and the first C/N0 value; channels with SV ID 0 are skipped |
| 18 | OkToSend | `0x49a8` | flow control in power-save mode **[inferred]** |
| 11, 12 | Ack / Nack | `0x49d8` | command completion, above |

`sceUsbGpsGetData` (builder at `0x3f34`) combines them:

- `mode` = 3D (2) when `mode1 & 7` is 4 or 6, 2D (1) when it is 1–5, otherwise
  not available (0).
- When `mode` is not 0, `quality` = DGPS (2) if bit 7 of `mode1` is set, else GPS (1), and
  latitude, longitude, altitude, speed and course are copied from message 41.
- The date, time and HDOP are copied from message 41 in every case.
- A satellite is marked as used when its ID is in the message 2 PRN list.

The trigonometry at `0x306c` belongs to `sceUsbGpsResetInitialPosition`, which converts a
latitude/longitude given by the game into ECEF for the reset message; the driver never
converts the receiver's output.

If the background read times out (`0x800201a8`), the driver calls `sceUsbRestart(2000)`.
A receiver therefore has to keep the stream flowing, as a real one does at 1 Hz.

**Attach and completion.** The attach callback (`0x2064`) reads the accessory info from
section 3.3: byte 3 is stored as a version (`0xb1`) and bytes 4–5 as a u16 (`0xb4`).
With a version of at least `0x16`, each type-3 message completes when a packet arrives on
EP2. With a lower version it completes when the interrupt transfer finishes, and the
driver pauses between chunks: 320 ms when the baud is 4,800, 9,600 or 38,400, otherwise
24 ms. **[static]** Whether the info block has arrived when the attach callback runs is
**[needs HW]**.

### 4.4 Saved assistance data **[static]**

- **File locations:** `sceUsbGpsSaveInitData` writes `flash1:/gps/init_data.bin`. The
  alternative locations are `ms0:gps_init_data.bin` and `host0:./gps_init_data.bin`,
  selected by `sceUsbGpsSetInitDataLocation`.
- **File format:** `GPSI` file magic and `ephm`, `alma` and `ecef` sections (strings at
  `0x5650`), holding ephemeris, almanac and the last ECEF fix.
- **Use:** on the next start the sections are written back with SiRF `0x95`/`0x80` for a
  faster fix.

## 5. Camera (`usbcam.prx`, PSP-300)

### 5.1 Descriptors **[static]**

The descriptors are static (device descriptor at `usbcam 0x9020`, configuration at
`0x90b8`). The camera is full speed only, because `devp_hi` is NULL.

| Item | Value |
| --- | --- |
| Driver | `USBCamDriver`, 3 endpoints |
| String | `"USB CAMERA"` |
| Interface 0 | class `0xFF`, EP `0x01` **bulk OUT**, 64 B |
| Interface 1 | class `0xFF`, EP `0x02` **isochronous OUT** (asynchronous), 896 B, `bInterval` 1 |

### 5.2 Commands **[static]**

Commands use type `0x0002` on the interrupt endpoint and are sent by `usbcam 0x0`.
`sceUsbCamIoctl` dispatches through a table of 22 entries `{code, set, get}` at `0x8f0c`.
The public `Set*` calls are thin wrappers over it.

| Wire cmd | Len | API (ioctl code) |
| --- | --- | --- |
| `0x01` | 32 | start video (setup block from `SetupVideo`/`SetupStill`), `0x3a68` |
| `0x02` | 0 | stop, `0x4e3c` |
| `0x05` | 1 | `SetZoom` (5) |
| `0x06` | 5 | ioctl `0x0A` |
| `0x2B` | 0 | query status. A 4-byte reply carries the lens-direction and auto-reverse bits that `GetLensDirection` and the lens-rotation callback use (`0x1e4`). |
| `0xA0` | 2 | `SetResolution` (9); also ioctl `0x0C` |
| `0xA1` / `0xA2` / `0xA3` | 1 | ioctls `0x0D` / `0x0E` / `0x0F` |
| `0xA4` | 1 | `SetSaturation` (3) |
| `0xA5` | 1 | `SetBrightness` (1) |
| `0xA6` | 1 | `SetContrast` (2) |
| `0xA7` | 1 | `SetSharpness` (4) |
| `0xA8` | 3 | ioctl `0x0B` |
| `0xA9` | 1 | `SetAntiFlicker` (`0x10`) |
| `0xAA` | 4 | ioctl `0x11` |
| `0xAB` | 2 | sent by an internal helper (`0x13c`) |
| `0xAC` | 1 | `SetImageEffectMode` (7) |
| `0xAD` / `0xAE` | 1 | ioctls `0x12` / `0x13` |
| `0xAF` | 1 | `SetEvLevel` (`0x14`) |
| `0x40` / `0x41` | 1 / 2 | get / set, ioctl `0x40000002` |
| `0x43` / `0x44` | 2 / 3 | get / set, ioctl `0x40000001`, sent with type `0x0003` |
| `0x09` | 0 | get, ioctl `0x40000003`, type `0x0003` |

- `SetReverseMode` (6) sends no command; the flip is done on the PSP side.
- The `Set*` values are passed through unchanged as the payload byte.

### 5.3 Data paths

- **Replies and stills on bulk EP1 (`0x3fec`, `0x3f7c`).** A command reply is matched by
  its command byte; up to 60 bytes are copied back to the caller. **[static]** A still
  image starts with a **6-byte header** whose first 4 bytes are the image size (u32 LE).
  64-byte packets follow until that size is reached or a short packet arrives. **[static]**
- **Video on isochronous EP2 (`0x3100`).** Each transfer is up to `0x700` bytes (two
  896-byte packets). Packets are concatenated into the frame buffer, and a transfer whose
  length is **not a multiple of 896** ends the frame (the divide by 7×128 at `0x31f0`).
  **[static]**
- **Frame content.** The frames are JPEG, as the PSPSDK API describes; the driver does not
  look inside them. **[inferred]**

### 5.4 Camera class requests **[static]**

The camera driver also answers vendor interface requests (table at `0x8edc`):

| Request | Handling |
| --- | --- |
| IN `0xC1`, `0x03` | replies `{0,0,0,0,2,0}` |
| IN `0xC1`, `0x08` | replies `{1,0,0,0,0,0,0,0}` |
| IN `0xC1`, `0x06` | listed in the table |
| OUT `0x41`, `0x07` and `0x09` | data stage received into a buffer |
| OUT `0x41`, `0x0A` | data stage received only in one state (`0x956e == 0x10`) |

Their meaning is **[needs HW]**.

## 6. Microphone: a role-reversed USB Audio Class 1.0 device **[static]**

Both `USBCamMicDriver` (in `usbcam.prx`) and `usbmic.prx` present the same standard
**UAC 1.0** descriptors (`usbcam 0x91d4`, `usbmic 0x1a58`). The string is
`"USB Accessory Mic"`.

- **Interface 0:** AudioControl (class 1, subclass 1), version 1.00, with an input
  terminal of type `0x0101` (USB streaming) and an output terminal of type `0x0301`.
- **Interface 1:** AudioStreaming. Alt 0 is empty. Alt 1 is PCM (format tag `0x0001`),
  Type I, **1 channel, 16-bit, one rate of 44,100 Hz**.
- **Endpoint `0x01`:** isochronous OUT, 128 bytes, `bInterval` 1, with a class-specific
  endpoint descriptor `07 25 01 …`.

So the accessory streams 44.1 kHz mono PCM **into** the PSP like a USB speaker would. That
is 88.2 bytes per 1 ms frame, within the 128-byte packet.

`usbmic.prx` holds a list of 18 game IDs (pointer table at `usbmic 0x1c58`). When the running title matches
one, `module_start` lowers an internal parameter from 16 to 15 before registering
(`usbmic 0xa68`). This is a per-title compatibility tweak; the parameter's role is
**[inferred]** to be a buffering setting.

The IDs are UCJS10009/33/34/35/50/51/53/54/66, UCKS45012/45044, UCES00254, UCAS40045/77/78
and NPUG80155/61/62.

## 7. TV tuners: 1seg (`usb1seg.prx`) and T-DMB (`usbdmb.prx`) **[static]**

The two drivers are near twins (DMB is the Korean T-DMB tuner). Both register accessory type
`0x0008` and use the same descriptor shape (`usb1seg 0x4ef8`, `usbdmb 0x4a88`):

- **Interface 0, alt 0:** no endpoints (idle).
- **Interface 0, alt 1:** one **isochronous OUT** endpoint `0x01`. `wMaxPacketSize` is
  **192**. `bInterval` is 2 at full speed (one packet per 2 ms) and 4 at high speed (one
  per 1 ms) (`usb1seg 0x35a8`).

**Stream.** 192 bytes is one 188-byte MPEG-2 TS packet plus a 4-byte header. **[inferred]**
At full speed that is about 768 kbit/s gross, above the roughly 416 kbit/s of a 1seg
service. The kernel driver does not look for the `0x47` sync byte; it passes raw packets up
to `oneseg_core.prx`, which holds the TS/1seg stack (`tuner`, `tunerInfo`, `tunerAntCtl`,
`tunerCPCtl`).

**Commands** (type `0x0008` on the interrupt endpoint):

| Driver | Command bytes |
| --- | --- |
| 1seg | `0x01`, `0x02`, `0x04`, `0x05`, `0x08`, `0x0A`, `0xF5`, `0xF6`, `0xFF` |
| T-DMB | `0x01`, `0x02`, `0x05`, `0x06`, `0x07`, `0x08`, `0x09`, `0x0A`, `0x0B`, `0xFD` |

`0x01` and `0x02` follow the start/stop pattern of the GPS driver. **[inferred]** The other
command meanings are **[needs HW]**: the exports of `sceUsb1Seg` and `sceUsbDmb` have no
public names, and the commands are reached through function tables.

The 1seg app enables the bus with PID `0x2CA` (section 3.1).

## 8. What this enables, and what is still open

**Settled by static analysis:**

- the transport of every accessory: endpoints, directions and packet sizes;
- the shared command framing on the interrupt endpoint;
- the trivial type-mask "authentication";
- the GPS chipset protocol (SiRF binary) and the messages it uses;
- the camera's frame-end rule;
- the microphone's standard UAC1 format.

**Practical consequence.** Any USB host that answers as the accessory can feed a stock PSP.
For example, a computer running libusb or a USB-host microcontroller could:

- act as a PSP-290: run the type check with `wValue = 4`, acknowledge SiRF commands with
  message 11, and stream SiRF messages 2, 4 and 41 on EP1;
- send JPEG frames as a camera.

The host must open the PSP after the game has called `sceUsbStart` and `sceUsbActivate`
with the right PID. **[inferred]** A GPS emulator built on this, with a PSP test program,
is in [`tools/psp-usb-accessories/`](../tools/psp-usb-accessories/README.md). It passes a
self-test against a simulated PSP but has not been run against a real PSP.

**Still open:**

- **[needs HW]** the meaning of the 4-byte header on the tuner packets and of the tuner
  commands;
- **[needs HW]** the camera's setup block (command `0x01`, 32 bytes) and the vendor control
  requests in section 5.4;
- **[needs HW]** the trigger of the second bus flag that the type check requires (section
  3.3).

## 9. Reproducing

```sh
python3 -I tools/me-firmware-re/nidb.py nids.json /path/to/psplibdoc-xml
export PRXDIS_NIDS=$PWD/nids.json
python3 -I tools/me-firmware-re/prxdis.py F0/kd/usbgps.prx info      # imports/exports
python3 -I tools/me-firmware-re/prxdis.py F0/kd/usbgps.prx usbdesc   # descriptor templates
python3 -I tools/me-firmware-re/prxdis.py F0/kd/usbgps.prx dis 2b48 2be0
```

Keep the decrypted firmware, NID database and listings outside the repository.
