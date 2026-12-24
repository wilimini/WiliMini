# PSP VME (Virtual Mobile Engine) Hardware & ISA Specification

Derived directly from all **246** 420-byte VME microcode binaries in `me_t2img.img.2` (and **244** in `meimg.img.2`), the **2** 120-byte partial AGU overlays in AAC/SBR, and all runtime MMIO/DMA drivers across `me_decomp/src/`.

---

## 1. Architectural Overview

Sony's **Virtual Mobile Engine (VME)** on the PSP Media Engine (ME) is a **4-lane, 2-stage reconfigurable SIMD/VLIW dataflow DSP**:

- **No instruction fetch / program counter:** Instead of running code from instruction memory, VME is programmed by loading a **420-byte (`0x1a4` = 105 × 32-bit words)** hardware configuration context directly into MMIO `0x440f8000..0x440f81a0`.
- **8 Processing Elements (PE0..PE7):** Organized as 4 primary Stage-1 PEs (`PE0..PE3`) and 4 secondary Stage-2 PEs (`PE4..PE7`), each with a 32-bit VLIW opcode and a dedicated `(imm_a, imm_b)` immediate constant pair.
- **3 × 4-lane Crossbar Matrices:** Nibble-indexed switches routing inputs, inter-stage data, and outputs across the 4 lanes.
- **12 Address Generator Units (AGUs):** 4 lanes × 3 ports (`RD_A`, `RD_B`, `WR_C`), each with a 6-word hardware 3D nested loop generator and a **5-bit cycle-exact pipeline start delay** (`0..31` cycles) so reads and writes stay lockstep-aligned with the PE pipeline depth.
- **64 KiB Dual-Banked VME SRAM:** Two 32 KiB banks (`0x44000000..0x44007fff` Bank A and `0x44020000..0x44027fff` Bank B), each partitioned into 4 × 8 KiB lane slices.

---

## 2. VME Memory Map

| Address Range | Size | Purpose |
| :--- | :--- | :--- |
| `0x44000000..0x44007fff` | 32 KiB | **VME SRAM Bank A** (8,192 × 32-bit words, DMA offsets `0x0000..0x1fff`; 4 × 8 KiB slices at `+0x0000, +0x2000, +0x4000, +0x6000`) |
| `0x44008000..0x4401ffff` | 96 KiB | Unmapped gap between Bank A and Bank B |
| `0x44020000..0x44027fff` | 32 KiB | **VME SRAM Bank B** (8,192 × 32-bit words, DMA offsets `0x8000..0x9fff`; 4 × 8 KiB slices at `+0x0000, +0x2000, +0x4000, +0x6000`) |
| `0x440f8000..0x440f81a3` | 420 B | **VME Microcode / Configuration Register File** (`105 × u32`, directly loaded from 420-byte microcode binaries) |
| `0x440ff000..0x440ff02f` | 48 B | **VME Host Control & DMA Engine Registers** |

---

## 3. Host Control & DMA Register Map (`0x440ff000`)

Reference implementation: [`src/05_vme_heap_rt/vme_hw.c`](../src/05_vme_heap_rt/vme_hw.c) and [`src/05_vme_heap_rt/vme_hw2.c`](../src/05_vme_heap_rt/vme_hw2.c).

| Register | Offset | Field / Usage |
| :--- | :--- | :--- |
| `0x440ff004` | `+0x04` | Clock / bus / scatter-gather enable (`vme_set_clock_cfg`; bit 15 `0x8000` set for MPEG-4 scatter-gather DMA) |
| `0x440ff008` | `+0x08` | **Command / Kick register** — writing an opcode starts DMA, microcode load, or execution |
| `0x440ff010` | `+0x10` | Host/EDRAM physical address: `(addr & 0x1fffffff) \| 0x40000000` |
| `0x440ff014` | `+0x14` | 1D count (`count - 1`) or 2D dimensions `((height - 1) << 16) \| (width - 1)` |
| `0x440ff018` | `+0x18` | VME SRAM offset (`0x0000..0x1fff` Bank A, `0x8000..0x9fff` Bank B) or config register word index (`0..0x68`) |
| `0x440ff01c` | `+0x1c` | Interrupt / status control mask (`vme_set_ctrl_1c` / `vme_clear_ctrl_1c`) |
| `0x440ff020` | `+0x20` | 2D DMA host stride (`stride << 2` for 32-bit, `stride << 1` for 16-bit) |
| `0x440ff024` | `+0x24` | 2D DMA secondary count (`count2 - 1`) |
| `0x440ff028` | `+0x28` | 2D DMA VME stride/offset `(p6 << 16) \| (p5 & 0xffff)` |
| `0x440ff02c` | `+0x2c` | Fill value / raw DMA parameter |

### Command Opcodes (`0x440ff008`)

| Opcode | C Wrapper | Description |
| :--- | :--- | :--- |
| `0x02` | `vme_cmd_02()` | Control / flush command |
| `0x03` | `vme_cmd_03_start()` | Start VME execution |
| `0x04` | `vme_dma_load_c(addr, dst_w, cnt_w)` | DMA `cnt_w` 32-bit words into config register bank `0x440f8000 + dst_w * 4`. `(addr, 0, 0x69)` loads a full 420-byte microcode; `(addr, 0x4b, 0x1e)` loads a 30-word (120-byte) AGU overlay for Lanes 2–3. |
| `0x05` | `vme_load_microcode(addr)` | Load one full 420-byte (`0x1a4`) microcode binary from `addr` into `0x440f8000..0x440f81a0`. |
| `0x08` | `vme_cmd_08()` | Sync / barrier / stop |
| `0x18` | `vme_cmd_18_sync()` | Execute loaded microcode and synchronize |
| `0x1d` | `vme_kick_mode_b(buf, count)` | Execute a contiguous array of `count` 420-byte microcodes: `((count - 1) << 8) \| 0x1d` (used by JPEG 14-step IDCT chain & `vme_hw_init`). |
| `0x1f` | `vme_kick_mode_a(list, count)` | Execute a pointer list of `count` 420-byte microcodes: `((count - 1) << 8) \| 0x1f` (used by MPEG-4 8/9-step chains). |
| `0x20` | `vme_dma_raw_b(val, dst, cnt)` | Constant fill VME SRAM |
| `0x21` | `vme_cmd_21(dst, cnt)` | Zero-fill VME SRAM |
| `0x28` | `vme_dma_raw_a(src, dst, cnt)` | Raw VME SRAM transfer |
| `0x40 / 0x42` | `vme_dma_load_a/d` | 1D DMA Host/EDRAM → VME SRAM |
| `0x48` | `vme_dma_load_b` | 1D DMA VME SRAM → Host/EDRAM |
| `0x50 / 0x52` | `vme_dma_2d_a/b` | 2D DMA Host → VME SRAM (32-bit / 16-bit stride) |
| `0x58 / 0x5a` | `vme_dma_2d_c/d` | 2D DMA VME SRAM → Host (32-bit / 16-bit stride) |
| `0x5b / 0x5d / 0x75 / 0x78 / 0x7d` | `vme_dma_stride_*` | Strided / scatter-gather descriptor-list DMA |
| `0x64` | `vme_kick_mode_64` | Extended kick mode |

---

## 4. 420-Byte (`0x1a4`) Microcode Binary Layout (`0x440f8000..0x440f81a0`)

| Byte Offset | Word Index | Count | Hardware Block |
| :--- | :--- | :-: | :--- |
| `+0x000..+0x00c` | `w00..w03` | 4 | **Stage-1 Processing Elements (`PE0..PE3`)** — 32-bit VLIW opcodes |
| `+0x010..+0x01c` | `w04..w07` | 4 | **Stage-2 Processing Elements (`PE4..PE7`)** — 32-bit VLIW opcodes (`0` in 1-stage kernels) |
| `+0x020..+0x05c` | `w08..w23` | 16 | **Immediate Constant Pairs** — 8 × `(imm_a, imm_b)` for `PE0..PE7` (`PEi` owns `w[8+2i], w[9+2i]`) |
| `+0x060..+0x068` | `w24..w26` | 3 | **Datapath / Accumulator / Butterfly Pipeline Control** |
| `+0x06c` | `w27` | 1 | **Stage-2 Pipeline Control** (always `0` when `PE4..PE7 == 0`; `0x00400000` = dual-stage butterfly feedback; `bits [31:28]` = 4-lane Stage-2 mask) |
| `+0x070..+0x078` | `w28..w30` | 3 | **Crossbar Routing Matrices** (`inA`, `inB/inter-stage`, `out`); 4 nibbles `[L3:12..15 \| L2:8..11 \| L1:4..7 \| L0:0..3]`, identity = `0x00003210` |
| `+0x07c` | `w31` | 1 | **Pixel Pack / Saturate / Clamp Control** (`bits [31:20]` = per-lane 3-bit clamp mode, e.g., `0x92400000` = 4-lane u8 `[0..255]`, `0x92000000` = 3-lane RGB; `bits [3:0]` = 4-lane clamp enable mask) |
| `+0x080` | `w32` | 1 | **Global AGU Timing / Arbitration Constant** = **`0x06880688`** (100% invariant across all 246 microcodes) |
| `+0x084..+0x1a0` | `w33..w104` | 72 | **12 Address Generator Units (`AGU00..AGU11`)** — 4 lanes × 3 ports × 6 words (`0x18` bytes/AGU, `0x48` bytes/lane) |

---

## 5. PE0..PE7 32-Bit VLIW Opcode Bitfields

Observed across 989 non-zero PE words (378 unique encodings) in `me_t2img.img.2`:

| Bits | Mask | Meaning |
| :--- | :--- | :--- |
| `[31:28]` | `0xf0000000` | Operand-A / cross-lane / feedback source routing (`0..3` lane select; `4..a` alternate/negate/Stage-2 cross-lane) |
| `[27:25]` | `0x0e000000` | Bit 25 (`0x02000000`) = **PE Enable** (870/989); Bit 26 (`0x04000000`) = extended/secondary input; Bit 27 (`0x08000000`) = special/clamp input |
| `[24:23]` | `0x01800000` | **2-bit Source Lane Index** (`0, 1, 2, 3`) for Operand B — clearly visible in 4-lane copy: `0x02008000`, `0x02808000`, `0x03008000`, `0x03808000` |
| `[22:20]` | `0x00700000` | Bit 21 (`0x00200000`) = **Multiply Enable (`A × B`)** (481/989); Bit 20 (`0x00100000`) & Bit 22 (`0x00400000`) = stage/datapath select |
| `[19:16]` | `0x000f0000` | **ALU Operation**: `0x0` = MUL/PASS, `0x2` = ADD/SUB, `0x4` = MAC/ACC, `0x6`/`0x7` = BIT/MASK, `0xa` = SHIFT (`0x020a4000` + `imm_b`), `0xc` = BITWISE AND (`&`, verified by `0x00ffffff`/`0x0000ffff`/`0x00ffff00` masks in AAC `0x00359f24`) |
| `[15:12]` | `0x0000f000` | Bit 15 (`0x8000`) = **Bypass / Direct Store**; Bit 14 (`0x4000`) = **Immediate Select** (reads `imm_a`/`imm_b` from `w08..w23`); Bit 13 (`0x2000`) = auxiliary flag (set with SAT/clamp) |
| `[11:8]` | `0x00000f00` | **Accumulate / MAC mode**: `0x0c00` = standard 32-bit fractional MAC accumulate (523/989); `0x0400` / `0x0800` = alternate accumulate/clamp modes |
| `[7]` | `0x00000080` | **Saturate / Clamp Enable** (e.g., `0x88022480` in JPEG CSC `[0..255]` clamp) |
| `[6]` | `0x00000040` | **Round-to-Nearest Enable** (`+ (1 << (shift - 1))` before right shift) |
| `[5]` | `0x00000020` | Unused (always `0` across all 989 PE words) |
| `[4:0]` | `0x0000001f` | **Post-multiply Arithmetic Right Shift (`0..31`)**: `0x17` = Q23, `0x16` = Q22, `0x15` = Q21, `0x14` = Q20, `0x11` = Q17, `0x10` = Q16, `0x0a` = Q10, `0x08` = Q8 |

---

## 6. 12 Address Generator Units (`w33..w104`, `+0x084..+0x1a0`)

Each of the 4 lanes has 3 dedicated AGUs (stride `0x48` bytes between lanes, `0x18` bytes = 6 words per AGU):

| Port | Lane 0 | Lane 1 | Lane 2 | Lane 3 | Role |
| :--- | :---: | :---: | :---: | :---: | :--- |
| **Port 0 (`RD_A`)** | `+0x084` (`AGU00`) | `+0x0cc` (`AGU03`) | `+0x114` (`AGU06`) | `+0x15c` (`AGU09`) | Read Port A (coefficients / Y,Cr,Cb / operand A) |
| **Port 1 (`RD_B`)** | `+0x09c` (`AGU01`) | `+0x0e4` (`AGU04`) | `+0x12c` (`AGU07`) | `+0x174` (`AGU10`) | Read Port B (samples / work buffer / operand B) |
| **Port 2 (`WR_C`)** | `+0x0b4` (`AGU02`) | `+0x0fc` (`AGU05`) | `+0x144` (`AGU08`) | `+0x18c` (`AGU11`) | Write Port C (output to VME SRAM) |

### 6-Word AGU Descriptor Format

| Word | Offset | Bitfield Specification |
| :--- | :---: | :--- |
| `AGU+0` | `+0x00` | `bit 31` = **Enable** (`0x80000000`)<br>`bit 26` (`0x04000000`) = **Element Width** (`1` = 32-bit word, `0` = 16-bit halfword)<br>`bits [25:24]` = **Loop/Addressing Mode** (`0..3`: 1D, 1D-alt, 2D, 3D — e.g., `0x87` = 32-bit 3D macroblock mode in MPEG-4)<br>`bits [20:16]` = **5-bit Cycle-Exact Pipeline Start Delay (`0..31` cycles)**: Reads start at `0` (or `1` skewed, or `6` for delayed Y in JPEG CSC); Writes start at **`6` cycles** for 1-stage PE0..PE3 (309/374 writes), **`7` cycles** with extra acc/shift, **`8..9` cycles** for 2-stage PE0..PE7, and **`13/16/19` cycles** for multi-stage JPEG CSC!<br>`bits [12:0]` = **13-bit VME SRAM Base Offset** (`0x0000..0x1fff` = 8,192 elements = 32 KiB bank) |
| `AGU+1` | `+0x04` | **Inner Loop (L1)**: `bits [27:16]` = stride; `bit 15` (`0x8000`) = repeat/hold flag (used for 2:1 horizontal chroma upsampling in JPEG CSC); `bits [14:0]` = end offset / `(count - 1)` |
| `AGU+2` | `+0x08` | **Middle Loop (L2) / Repeat Count**: default `0x00008000` (inactive); active = `(stride_L2 << 16) \| (count_L2 - 1)` (e.g., `h_div + 0xffff` for chroma horizontal repeat in `jpeg_csc_vme_ycbcr_to_rgba_sub`) |
| `AGU+3` | `+0x0c` | **Outer Loop (L3)**: default `0x0000c000` (inactive); active = `(stride_L3 << 16) \| (count_L3 - 1)` |
| `AGU+4` | `+0x10` | **Wrap / Modulo / Phase Config**: default `0x00020000`; `bit 28` (`0x10000000`) = odd-phase complex/interleaved flag (verified in AAC overlays `0x00359aec`/`0x00359b64`); `bits [15:0]` = modulo/wrap mask |
| `AGU+5` | `+0x14` | **End-of-Loop / Circular Addressing Flags**: default `0x00030000`; `0x80030000` = circular/FFT addressing; `0xe0030007` = 8×8 IDCT block addressing; `0x003b0000` = hardware reset (`vme_hw_init`) |
