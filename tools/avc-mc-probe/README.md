# PSP AVC Hardware Motion Compensation Probe

Minimal bare-metal kernel PRX (`avc_mc_verify.prx`) that drives the Sony PSP
H.264/AVC ASIC Bank `0x04xx` Motion Compensation engine **standalone** on the
Media Engine — without Bank `0x03xx` (Main Profile entropy decoder) or Bank
`0x05xx` (hardware MV predictor).

See [`docs/psp-avc-hardware-mc.md`](../../docs/psp-avc-hardware-mc.md) for the
full register map, clock/reset sequence, and reverse-engineering notes.

## What It Tests

1. **Sub-pixel MC verification** (`op = 0`): runs 5 full 480×272 frames with
   `MV = (0, 0)`, `(+1.0, 0)`, `(0, +1.0)`, `(+0.5, 0)` (half-pel), and
   `(+0.25, +0.75)` (quarter-pel) and records output bytes from ME EDRAM.
2. **480×272 benchmark** (`op = 1`): 50 frames of 30×17 (510 MBs) worst-case
   quarter-pel MC (`MV = (+0.25, +0.75)`).
3. **640×360 benchmark** (`op = 2`): 50 frames of 40×23 (920 MBs) worst-case
   quarter-pel MC, exceeding Sony's 480×272 `sceVideocodec` software limit.
4. **ME EDRAM → Main RAM copy benchmark** (`op = 3`): 50 copies of 384 KB via
   ME CPU loop.

Results are written to `host0:/build/avc-probe/verify_res.txt`.

## Build

Requires the PSP toolchain (`$PSPDEV/bin` on `PATH`) and initialized submodules
(`third_party/psp-media-engine-custom-core`). Run from the repository root:

```sh
PSPSDK=$(psp-config --pspsdk-path)
mkdir -p build/avc-probe/inc
ln -sfn "$PWD/third_party/psp-media-engine-custom-core" build/avc-probe/inc/me-core-mapper

psp-gcc -Os -G0 -Wall -Wno-unused-but-set-variable \
  -ffunction-sections -fdata-sections -D_PSP_FW_VERSION=660 \
  -Ibuild/avc-probe/inc -Idecoder/me \
  -Ithird_party/psp-media-engine-custom-core -I"$PSPSDK/include" \
  tools/avc-mc-probe/avc_mc_verify.c tools/avc-mc-probe/syscon_stub.S \
  decoder/me/custom_core_runtime.c \
  third_party/psp-media-engine-custom-core/me-core-mapping.c \
  third_party/psp-media-engine-custom-core/me-lib.c \
  -L"$PSPSDK/lib" -nostartfiles -Wl,-q,-T"$PSPSDK/lib/linkfile.prx" \
  -Wl,-zmax-page-size=128 -Wl,--gc-sections \
  -lpspkernel -lpspsdk -lpsppower -lc -lpspkernel \
  -o build/avc-probe/avc_mc_verify.elf
psp-fixup-imports build/avc-probe/avc_mc_verify.elf
psp-prxgen build/avc-probe/avc_mc_verify.elf build/avc-probe/avc_mc_verify.prx
```

## Run on Real Hardware (PSPLink)

Tested on PSP-3000 with 6.61 ARK-5 (real hardware only; PPSSPP does not emulate
raw AVC ASIC registers):

```text
cd host0:/
./build/avc-probe/avc_mc_verify.prx
```

## Attribution

Uses `decoder/me/custom_core_runtime.c` and mcidclan's MIT-licensed
`psp-media-engine-custom-core` (`me-core-mapping.c`, `me-lib.c`,
`hw-registers.h`) to launch custom code on the Media Engine.
