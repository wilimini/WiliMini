# PSP VME Microcode Subsystem Deep-Dive (All 246 Kernels)

Complete breakdown of every VME microcode binary embedded in `me_t2img.img.2` (`0x00340000..0x003cf6a0`) and comparison with PSP-1000 `meimg.img.2` (`0x00101000..0x0018b040`).

---

## Summary Table

| # | Subsystem | Blobs | Address Range (`me_t2img.img.2`) | 2-Stage PEs | Immediate Consts | Load / Kick Pattern |
| :-: | :--- | :-: | :--- | :-: | :-: | :--- |
| 1 | **AAC / SBR** | **16** (+2 overlays) | `0x00358dcc..0x0035a8fc` | 7 | 3 | `vme_load_microcode` + `vme_dma_load_c(0x4b, 0x1e)` + MMIO patch |
| 2 | **JPEG IDCT** | **11** (→ 14-step chain) | `0x0035b8c0..0x0035cacc` | 7 | 8 | Copied to RAM, patched by `jpeg_vme_patch_ucode`, kicked via `vme_kick_mode_b(..., 0xe)` |
| 3 | **ATRAC3** | **55** | `0x0036c224..0x00371c60` | 1 | 0 | `vme_dma_load_c(addr, 0, 0x69)` (23 direct + 32 table-indexed) |
| 4 | **ATRAC3+** | **41** | `0x0039d8a8`, `0x003a4a68..0x003a8c08` | 0 | 0 | `vme_load_microcode` (40 direct + 1 table slot `0x003a55e4`) |
| 5 | **MP3** | **44** | `0x003b2280..0x003b5f34`, `0x003bc7e8..0x003bd364` | 1 | 2 | `vme_dma_load_c(addr, 0, 0x69)` & `vme_load_microcode` |
| 6 | **PEQ** | **45** | `0x003bd380..0x003c20ec` | 0 | 2 | `vme_load_microcode` (25 × `0x1c0`-aligned 5-band EQ + 20 × `0x1a4` post-EQ) |
| 7 | **MPEG-4 IDCT/MC** | **13** (→ 8/9-step chains) | `0x003c2130..0x003c3684` | 10 | 3 | Copied to RAM, patched by `mpeg4_vme_patch_*`, kicked via `vme_kick_mode_a(..., 8/9)` |
| 8 | **AudioProc** | **15** | `0x003c8168..0x003c9a04` | 0 | 0 | `vme_load_microcode` + heavy runtime MMIO overrides |
| 9 | **JPEG CSC** | **5** | `0x003c9a04..0x003ca238` | 5 | 5 | `vme_load_microcode` + runtime chunk/alpha/chroma-repeat MMIO |
| 10 | **VME HW Init** | **1** | `0x003cf4f8..0x003cf69c` | 0 | 0 | Loaded by `vme_hw_init` (`0x88320ce8`) at ME boot |
| | **TOTAL** | **246** | **103,320 bytes (100.9 KiB)** | **31** | **23** | **100% accounted for** |

### PSP-1000 (`meimg.img.2`) vs PSP-2000/3000 (`me_t2img.img.2`)

- **244 / 244** microcodes in `meimg.img.2` are **bit-for-bit identical** to `me_t2img.img.2`.
- `me_t2img.img.2` adds **2 Slim-only microcodes** at the end of the AAC/SBR cluster:
  - `0x0035a5b4` (`aac_vme_hw_18f50`): 8-PE (2-stage), 12-AGU, 16-bit Q23 (`0x02a00057 / 13a00057 / 12a00057 / 03a00057`), write delays `8..9` cycles.
  - `0x0035a758` (`aac_vme_hw_1a0b4`): 8-PE (2-stage), 12-AGU, 16-bit Q23, write delays `8..9` cycles.

---

## 1. AAC / SBR (16 Microcodes + 2 Partial AGU Overlays)

Location: `0x00358dcc..0x0035a8fc` (callers in [`src/03_aac/aac_imdct_sbr_vme.c`](../src/03_aac/aac_imdct_sbr_vme.c) and [`src/03_aac/aac_sbr_bs_qmf.c`](../src/03_aac/aac_sbr_bs_qmf.c)).

- **QMF / IMDCT 2-Stage Complex Butterflies (Q20 & Q23):**
  - `0x00358dcc` (`aac_vme_hw_0f15c`) & `0x00358f70` (`aac_vme_hw_0eb84`): 16-bit, 8-PE, 12-AGU Q20 (`0x54`) complex multiply-butterfly kernels (`wrD=8,9`).
  - `0x0035a5b4` (`aac_vme_hw_18f50`) & `0x0035a758` (`aac_vme_hw_1a0b4`): Slim-only Q23 (`0x57`) counterparts.
- **32-Bit Q21/Q22 QMF Analysis & Synthesis Filterbanks:**
  - `0x00359114` (`aac_vme_hw_0e72c`), `0x003592b8` (`aac_vme_hw_0ec24`): 32-bit Q21 (`0x55`) 6-AGU filter stages.
  - `0x0035945c..0x00359948` (4 kernels in `aac_vme_hw_0e908`) & `0x00359bdc..0x00359d80` (2 kernels in `aac_vme_hw_0ee60`): 32-bit Q22 (`0x56`) MAC filterbank stages.
  - **2 Partial 120-Byte (30-Word) AGU Overlays (`0x00359aec`, `0x00359b64`):** Loaded via `vme_dma_load_c(addr, 0x4b, 0x1e)` directly over `AGU07..AGU11` (`+0x12c..+0x1a0`). They swap even/odd SRAM bases (`0x600 ↔ 0x601`, `0x400 ↔ 0x401`) and toggle `AGU+4` bit 28 (`0x10000000`) for interleaved real/imaginary complex QMF phases.
- **Hardware LCG PRNG for AAC PNS / SBR Noise Synthesis (`0x00359f24`, `aac_vme_hw_0d580`):**
  - Embeds the Numerical Recipes LCG increment `0x3c6ef35f` (`1013904223`) in `PE0/PE2/PE3` (`imm_b`) with `MUL MAC/ACC IMM` (`x = 1664525*x + 1013904223`), followed by Stage-2 `PE4/PE6/PE7` bitwise `AND` (`ALU_OP 0xC`) with `0x00ffffff`, `0x0000ffff`, `0x00ffff00` to extract masked pseudo-random noise words.
- **SBR Envelope / Bit-Packing / Dynamic Shift (`0x0035a0c8`, `0x0035a26c`, `0x0035a410`):**
  - `aac_vme_hw_07978` and `aac_fn_07858` (with immediate masks `0x0007ffff`, `0x0003ffff`, `0x00000001`), plus heavy runtime MMIO overrides to `0x440f8024/34` (shift) and `0x440f809c..0x440f8148` (AGU bases/counts).

---

## 2. JPEG IDCT / Decode (11 Templates → 14-Step Chained Pipeline)

Location: `0x0035b8c0..0x0035cacc` (copied by `jpeg_fn_03000`, patched by `jpeg_vme_patch_ucode` in [`src/02_jpeg/jpeg_vme.c`](../src/02_jpeg/jpeg_vme.c), and kicked via `vme_kick_mode_b(u, 0xe)`).

Sony expands the **11** ROM templates into a **14-step (`0x16f8 = 14 × 0x1a4` bytes)** contiguous microcode chain in RAM:
1. **Pre-scale / Dequant Shift (`0x0035b8c0`, `0x0035ba64`):** `PE0..3 = 0x020a4000..` with `imm_b = 11` (`0x0b`) arithmetic shift.
2. **Row 1D IDCT Butterflies (`0x0035bc08`, `0x0035bdac`, `0x0035bf50`):**
   - `0x0035bc08`: Q23 multiply by $\frac{\sqrt{2}}{2} \times 2^{23}$ (`0x005a8279`, `RND ASR#23`).
   - `0x0035bdac` / `0x0035bf50`: 16-bit, 8-PE, 10-AGU Q23 butterfly stages with `cfg5 = 0xe0030007` (8-point block wrap).
3. **4-Way Lane-Rotated Transpose / Shift (`0x0035c0f4` expanded across 4 slots `+0x690..+0xb7c`):**
   - `jpeg_vme_patch_ucode` rotates `PE0..PE3` and `xbar` (`0x3210 → 0x2103 → 0x1032 → 0x0321`) across 4 consecutive 420-byte slots with `imm_b = 3` (`0x03`) to transpose 8×8 blocks across the 4 VME SRAM lane slices!
4. **Column 1D IDCT Butterflies (`0x0035c298`, `0x0035c43c`):** Q21 (`0x15`) butterflies using $\frac{\sqrt{2}}{4} \times 2^{23}$ (`0x002d413c`) and $0.5 \times 2^{23}$ (`0x00400000`).
5. **Level Shift `+128` & `[0..255]` Clamp (`0x0035c5e0`, `0x0035c784`):** Adds `0x00020000` (`128 << 10`), shifts Q10 (`0x0a`), clamps via `w31 = 0x9240000f` and `imm_a = 0x000000ff` (255).
6. **Final Block Copy (`0x0035c928`):** Pure 4-lane copy (`0x02008000..0x03808000`).

---

## 3. JPEG CSC — YCbCr → RGBA & Chroma Upsampling (5 Microcodes)

Location: `0x003c9a04..0x003ca238` (callers in [`src/04_jpeg_csc/jpeg_csc_vme.c`](../src/04_jpeg_csc/jpeg_csc_vme.c)).

- **Pass 1 — R, B, A (`0x003c9a04`):**
  - `PE4 / PE6`: `Cr - 128`, `Cb - 128` (`imm_b = 0xffffff80`)
  - `PE1 / PE2`: `(Cr - 128) * 1.402 >> 16` (`0x000166e9`), `(Cb - 128) * 1.772 >> 16` (`0x0001c5a2`), `RND ASR#16`
  - `PE0 / PE3`: `clamp(Y + PE1, 0, 255)` and `clamp(Y + PE2, 0, 255)` (`Y` read delayed by `6` cycles via `AGU00 = 0x84060000` to meet the 6-cycle multiply result!)
  - `PE5`: Alpha byte patched at runtime into `w19` (`0x440f804c = alpha << 8`)
  - `w31 = 0x92000000` (3-channel RGB u8 saturation), writes at `delay=13` and `delay=16` cycles.
- **Pass 2 — G (`0x003c9ba8`):**
  - `PE2 / PE3`: `(Cr - 128) * 0.71414 >> 16` (`0x0000b6d2`) and `(Cb - 128) * 0.34414 >> 16` (`0x0000581a`), subtracted from `Y` and clamped (`delay=19` cycles).
  - For subsampled `4:2:0` / `4:2:2` inputs (`jpeg_csc_vme_ycbcr_to_rgba_sub`), the driver sets `AGU+1` bit 15 (`0x8000`, repeat/hold) and `AGU+2 = h_div + 0xffff` on the Cb/Cr read AGUs for zero-overhead hardware 2:1 horizontal upsampling!
- **Chroma Upsampling Filters (`0x003c9d4c`, `0x003c9ef0`, `0x003ca094`):** Used by `jpeg_csc_vme_chroma_upsample` with Q2/Q4 (`[1,3]` / `[1,3,3,9]` bilinear taps) and `w31 = 0x92400000`.

---

## 4. MPEG-4 IDCT & Motion Compensation (13 Templates → 8/9-Step Chains)

Location: `0x003c2130..0x003c3684` (copied by `mpeg4_fn_51efc`, patched by `mpeg4_vme_patch_*`, fed by hardware scatter-gather DMA descriptor lists in [`src/11_mpeg4/mpeg4_vme_dma.c`](../src/11_mpeg4/mpeg4_vme_dma.c), and executed via `vme_kick_mode_a(..., 8)` for intra or `vme_kick_mode_a(..., 9)` for inter macroblocks).

- **3D Macroblock Addressing (`AGU+0 = 0x87xxxxxx`):** Uses 32-bit 3D nested loop mode (`mode = 3`) to traverse 8×8 blocks inside 16×16 macroblocks.
- **Templates `0x003c2130..0x003c34e0` (13 blobs):**
  - `0x003c2130`, `0x003c22d4`: 2-stage block pre-fetch / transpose (`wrD=3`).
  - `0x003c2478`: Arithmetic shift (`imm_b = 11` = `0x0b`).
  - `0x003c261c`, `0x003c27c0`, `0x003c2b08`, `0x003c2cac`: Row & Column Q23 1D IDCT butterflies (`0x005a8279` = $\frac{\sqrt{2}}{2} \times 2^{23}$).
  - `0x003c2964`: Intermediate Q3 shift/transpose (`wrD=11`).
  - `0x003c2e50`, `0x003c2ff4`, `0x003c333c`: Q10 (`0x0a`) residual scaling & half-pel/quarter-pel MC interpolation (`0x003c2e50` sets `w31 = 0x00000003` for 2-lane clamp).
  - `0x003c3198`, `0x003c34e0`: Final residual add + `[0..255]` pixel clamp (`w31 = 0x9240000f`, `PE0..3 = 40022480..71822480`).

---

## 5. ATRAC3 (55 Microcodes)

Location: `0x0036c224..0x00371c60` (loaded via `vme_dma_load_c(addr, 0, 0x69)`). Largest VME microcode consumer in the firmware:

- **`0x0036c224..0x0036dac0` (16 blobs, 4×4 table):** Dynamically indexed by `atrac3_fn_3797c` (`param_7 * 0x690 + param_8 * 0x1a4 + 0x36c224`) and `atrac3_fn_36fa0` (`param_4 * 0x690 + 0x36cf44`) for 4-band QMF subband synthesis & gain-control windowing.
- **`0x0036dc64..0x0036fed8` (22 blobs, direct):** Called by `atrac3_fn_37d7c` (1), `atrac3_fn_3797c` (17: Q25/Q22/raw MAC MDCT/IMDCT butterflies), and `atrac3_fn_38048` (4: Q22/Q28 tonal synthesis & overlap-add).
- **`0x0037007c..0x00371918` (16 blobs, 12+4 tables):** Dynamically indexed by `atrac3_fn_34f98` (`param_5 * 0x1a4 + 0x37007c`, 12 blobs) and `atrac3_fn_34b9c` (`uVar17 * 0x1a4 + 0x37142c`, 4 blobs).
- **`0x00371abc` (1 blob):** Direct MAC kernel in `atrac3_fn_36aec`.

---

## 6. ATRAC3+ (41 Microcodes)

Location: `0x0039d8a8` (1 blob in `atrac3p_dispatch_3a0d8`) + `0x003a4a68..0x003a8c08` (40 blobs, all 1-stage `PE0..PE3` loaded via `vme_load_microcode`):

- **`atrac3p_fn_44d48` (10 blobs):** Core Q28/Q22 16-band QMF/IMDCT synthesis MAC stages.
- **`atrac3p_fn_4414c` (6 blobs):** Q21 complex butterfly & subband synthesis stages (`wrD=4,6,7`).
- **`atrac3p_fn_448b0` (5 blobs):** Q14 gain-compensation & 4-lane copy kernels.
- **`atrac3p_fn_42cbc` (4 blobs), `atrac3p_fn_450a0` (4 blobs), `atrac3p_fn_41ddc` (4 blobs), `atrac3p_fn_433dc` (2), `atrac3p_fn_45304` (2), `atrac3p_fn_45708/45a44` (2), plus 1 table slot (`0x003a55e4`):** Joint-stereo, windowing, and overlap-add kernels.

---

## 7. MP3 (44 Microcodes)

Location: `0x003b2280..0x003b5f34` (37 blobs, loaded via `vme_dma_load_c(addr, 0, 0x69)`) + `0x003bc7e8..0x003bd364` (7 blobs in `mp3_fn_4c7fc`):

- **`mp3_fn_4a068` (12 blobs) & `mp3_fn_4a4f4` (6 blobs):** 18-point and 6-point IMDCT (Q23/Q21) + alias-reduction butterflies.
- **`mp3_fn_47dac` (6 blobs), `mp3_fn_4b4f8` (5 blobs), `mp3_fn_4725c` (3 blobs), `mp3_fn_4b304` (2 blobs), `mp3_fn_4c58c` (3 blobs):** 32-band polyphase synthesis filterbank (`0x003b2c58`/`0x003b2dfc` embed shift `0x17` = 23).
- **`mp3_fn_4c7fc` (7 blobs):** Stereo / intensity / MS-stereo post-processing & Q19/Q23 PCM scaling.

---

## 8. PEQ — 5-Band Parametric Equalizer (45 Microcodes)

Location: `0x003bd380..0x003c20ec` (all 1-stage `PE0..PE3` loaded via `vme_load_microcode`):

- **5-Band Biquad IIR EQ (`0x003bd380..0x003bfd80`, 25 blobs at `0x1c0` = 64-byte aligned stride):**
  - 5 identical 5-kernel groups (`Q23 MAC × 2`, `4-lane copy × 2`, `Q22 MAC × 1`) for Bands 0..4 (`0x003bd380`, `peq_vme_hw_4d430`, `peq_vme_hw_4d700`, `peq_vme_hw_4d9d0`, `peq_vme_hw_4dca0`).
- **Post-EQ Gain / Limiter / Mixer (`0x003c001c..0x003c1f48`, 20 packed `0x1a4` blobs in `peq_fn_4e1f8`):**
  - Includes Q8 shift kernels (`0x003c001c`, `0x003c1f48` with `imm_b = 8`), Q23 MAC stages, and output channel routing.

---

## 9. AudioProc — Generic Audio DSP & Resampler (15 Microcodes)

Location: `0x003c8168..0x003c9a04` (callers in [`src/13_audio_proc/`](../src/13_audio_proc/)):

- **`0x003c830c` (`audioproc_fn_74fec`):** Zero-PE (`PE0..7 = 0`) SRAM clear/fill template.
- **`0x003c84b0` (`audioproc_fn_7486c`, `audioproc_fn_7701c`):** Pure 4-lane copy (`PE0..3 = 0x02008000..0x03808000`, `AGU` bases patched at runtime via MMIO).
- **`0x003c87f8` (`audioproc_fn_78260`, Q17) & `0x003c899c` (`audioproc_fn_78644`, Q16):** Polyphase FIR / resampler MAC templates (called in loops with runtime MMIO AGU overrides).
- **`0x003c8168`, `0x003c8654`, `0x003c8b40..0x003c9860` (11 blobs):** Mixing, gain scaling, and multi-channel DSP stages (`audioproc_fn_747a0`, `74fec`, `75780`, `77fb8`).

---

## 10. VME Hardware Init (`0x003cf4f8`, 1 Microcode)

Located at the very end of `me_t2img.img.2` (`0x003cf4f8..0x003cf69c`, 4 bytes before EOF) and loaded by `vme_hw_init` (`0x88320ce8`) at ME boot:

- `PE0..PE7 = 0`, `xbar = 0x3210 / 0x3210 / 0x3210`, `w32 = 0x06880688`.
- All 12 AGUs identically set to `w0 = 0x80000000`, `w1 = w2 = w3 = 0x00010007`, `w4 = 0x00020000`, `w5 = 0x003b0000` — resets and primes all 12 hardware AGU state machines before any codec runs.
