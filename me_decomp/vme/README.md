# PSP Media Engine VME (Virtual Mobile Engine) Analysis

This directory contains the silicon-level hardware specification, subsystem kernel deep-dive, complete 246-binary catalog, and standalone disassembler for Sony's **Virtual Mobile Engine (VME)** DSP coprocessor as used in PSP Media Engine firmware (`me_t2img.img.2` and `meimg.img.2`).

No proprietary Sony firmware binaries are included in this repository; provide your own decrypted KL4E-decompressed ME data image (`me_t2img.img.2` or `meimg.img.2`) or standalone 420-byte VME microcode dump to run `vme_disasm.py`.

## Contents

- [`VME_ISA.md`](VME_ISA.md) — Complete VME hardware & ISA specification:
  - Host/DMA controller MMIO (`0x440ff000..0x440ff02c`) and command opcodes
  - Dual-bank 64 KiB VME SRAM architecture (`0x44000000..0x44007fff` Bank A, `0x44020000..0x44027fff` Bank B)
  - 420-byte (`0x1a4` = 105 × `u32`) configuration register file (`0x440f8000..0x440f81a0`)
  - PE0..PE7 32-bit VLIW opcode bitfields, immediate constant pairs, crossbar matrices, pixel clamp, and 12-AGU 3D loop/pipeline-delay descriptors
- [`VME_SUBSYSTEMS.md`](VME_SUBSYSTEMS.md) — Kernel-by-kernel deep-dive across all 10 VME-using subsystems (246 microcodes + 2 partial AGU overlays), including PSP-1000 (`meimg.img.2`) vs PSP-2000/3000 (`me_t2img.img.2`) comparison, JPEG 14-step and MPEG-4 8/9-step chained pipelines, and JPEG CSC YCbCr→RGBA math
- [`vme_ucodes_catalog.tsv`](vme_ucodes_catalog.tsv) — Complete 246-row metadata and register-signature catalog for every VME microcode binary in `me_t2img.img.2`
- [`vme_disasm.py`](vme_disasm.py) — Standalone Python 3 VME microcode disassembler, firmware scanner, and firmware differ

## Quickstart (`vme_disasm.py`)

```sh
# Scan a decrypted me_t2img.img.2 and list all 246 VME microcodes by subsystem
python3 me_decomp/vme/vme_disasm.py scan /path/to/me_t2img.img.2

# Disassemble a specific microcode (e.g. JPEG CSC YCbCr->RGBA Pass 1 @ 0x003c9a04)
python3 me_decomp/vme/vme_disasm.py dump /path/to/me_t2img.img.2 0x003c9a04

# Disassemble a standalone 420-byte VME microcode binary
python3 me_decomp/vme/vme_disasm.py bin /path/to/kernel_420b.bin

# Diff VME microcodes between PSP-2000/3000 (me_t2img.img.2) and PSP-1000 (meimg.img.2)
python3 me_decomp/vme/vme_disasm.py diff /path/to/me_t2img.img.2 /path/to/meimg.img.2
```
