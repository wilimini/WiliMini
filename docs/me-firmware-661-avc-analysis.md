# PSP 6.61 ME firmware: AVC MC/weighting registers and the PSP-1000 driver

Static analysis of the official PSP 6.61 updater's Media Engine images, written to
(1) close the open questions on hardware motion compensation (MC) and weighted
prediction, and (2) say what must change to run the standalone Bank `0x04xx` MC
path from PR #68 on a PSP-1000.

It builds on the existing reverse-engineering notes (`docs/psp-avc-hardware-mc.md` on
branch `docs/psp-avc-hardware-mc`, PR #66, issues #67 and #69), which cover the
`avc_rd`/`avc_wr` instructions, the clock recipe and the Slim (`me_t2img`) MC protocol.
Entropy decoding (Bank `0x03xx`, CABAC/CAVLC) and the other banks are covered in
`docs/me-avc-asic-banks.md`.

Everything below is **static analysis only**: no new hardware or emulator run was made
for this document. Each claim is tagged:

- **[static]**: read directly from Sony code at the given address;
- **[inferred]**: follows from static evidence but the hardware meaning is not proven;
- **[needs HW]**: needs a PSPLink probe before relying on it.

## 1. Inputs and method

| Item | Value |
| --- | --- |
| Updater | standard PSP 6.61 `EBOOT.PBP`, SHA-256 `dc23a6dabdaed40bbfaad811d1f170346b911ba9750478fe5928d9f10c94f552` (same pin as `tools/ppsspp/prepare-me-firmware.py`) |
| Extractor | `John-K/pspdecrypt` @ `c156627db7634d395c380c0a9589130f603307fc`, run as `pspdecrypt -A -O out 661.PBP` (full decryption, unlike the PPSSPP script's `-e`) |
| Decrypted `meimg.img` | 513,828 B, SHA-256 `5b85b6a0…9185d0`, code at `0x88300000` |
| Decrypted `me_t2img.img` | 582,036 B, SHA-256 `79bf4387…6d25db`, code at `0x88300000` |
| Tools | `tools/me-firmware-re/` (capstone + custom decoding of `avc_rd`/`avc_wr` and Allegrex `max`/`min`) |

No firmware bytes are stored in the repository. The excerpts below are short disassembly
quotations with addresses so the reader can find them in their own extraction.

## 2. Which ME image runs where

`me_wrapper.prx` export `sceMeCore_driver 0x5DFF5C50` (`sceMeBootStart(mode)`, at
segment offset `0x1d6c`) chooses the image **[static]**:

```text
1d78  addiu a0, a0, -1 ; sltiu v1, a0, 4      mode must be 1..4
1dac  jal   sceSysregGetTachyonVersion        (NID 0xE2A5D1EE)
1db4  ori   s1, 0x4f, 0xffff ; slt v1, s1, v0 Tachyon > 0x004FFFFF ?
1dcc  movn  s2, 3, (mode != 2)                new Tachyon: every mode except 2 becomes 3
1e18  bnez  (Tachyon > 0x004FFFFF) -> "flash0:/kd/resource/me_t2img.img"
1e2c  mode == 1 -> me_sdimg.img
1e40  mode == 4 -> me_blimg.img
1e50  otherwise -> meimg.img
```

| Tachyon version | Mode 1 | Mode 2 / 3 | Mode 4 |
| --- | --- | --- | --- |
| `> 0x004FFFFF` | `me_t2img` | `me_t2img` | `me_t2img` |
| `<= 0x004FFFFF` | `me_sdimg` | `meimg` | `me_blimg` |

`utility.prx` issues the mode changes **[static]**: when loading internal module ID
`0x3fe` it boots mode 3, when loading `0x3ff` mode 4, and mode 2 when unloading
`0x3ff`. The encrypted image is read to `0x883ff000 - size` (64-byte aligned) and
must be smaller than `0x64000` bytes.

Consequences:

- The split is by **Tachyon revision, not by model name**. Community board
  listings (PSPident data, quoted on the Exophase "getting to know your psp
  motherboards" thread) put the last PSP-1000 board, TA-086, at Tachyon `0x00400000`
  and the first PSP-2000 boards (TA-085, TA-088) at `0x00500000`. So the
  `0x004FFFFF` cut is the PSP-1000 / PSP-2000 boundary, and "PSP-1000 vs Slim and
  later" describes it. (An earlier version of this note wrongly placed early
  PSP-2000 boards at `0x00300000`/`0x00400000`.)
- The image names are not explained anywhere in the firmware. `bl` very likely means
  Baseline: mode 4 is the Baseline/CAVLC mode, and `me_blimg` parses CAVLC in
  software. `sd` is unresolved: no kernel module in 6.61 boots mode 1 directly
  (`utility.prx` boots 2, 3 and 4), and `vshbridge.prx` only forwards a mode from VSH.
- `me_sdimg` has the same AVC register profile as `meimg` (239 registers,
  108 reads, 358 writes). `me_blimg` keeps Banks `0x04xx`/`0x05xx` but only 9 Bank
  `0x03xx` registers.

| Image | AVC registers | Reads / writes | Registers per bank `00/01/02/03/04/05` |
| --- | ---: | ---: | --- |
| `meimg` | 239 | 108 / 358 | 2 / 2 / 4 / 60 / 92 / 79 |
| `me_t2img` | 240 | 196 / 399 | 2 / 2 / 4 / 71 / 80 / 81 |
| `me_sdimg` | 239 | 108 / 358 | same as `meimg` |
| `me_blimg` | 187 | 112 / 232 | 1 / 2 / 4 / 9 / 92 / 79 |

## 3. What is identical on both drivers

These parts of the Slim recipe carry over to the PSP-1000 driver unchanged:

- **ME-side clock/reset helpers** **[static]**. The routines that touch
  `0xbc100050`, `0xbc100054` and `0xbc10005c` are the same code, shifted by `0x34`
  (`meimg 0x88301988..0x88301b2c` vs `me_t2img 0x883019bc..0x88301b60`).
  So `me_avc_mc_init()`'s clock writes need no model switch. They are still
  **[needs HW]** on a PSP-1000.
- **Per-frame MC defaults** **[static]**: `meimg 0x8833c7ac..0x8833c884` and
  `me_t2img 0x88369338..0x88369410` write the same sequence (`0x043f = 3`,
  MV/ref registers `0`, weight words `0x0101`).
- **MB-type, MV and weight registers** **[static]**. Apart from `0x0450`, every register
  in `0x0430..0x0482` has the same number of read and write sites in both images.
  The explicit-weight blocks (`meimg 0x8833eab0`, `me_t2img 0x8836d394`) pack values
  identically (section 5).
- **Stream DMA and window** **[static]**: `0x0111 = (phys >> 22) << 16`, followed by the
  `0x0200..0x0203` DMA helper (`meimg 0x8833a468`, `me_t2img 0x88367094`).

### 3.1 Register file layout: four quadrant groups

The frame-init block shows that the 0x044x–0x047x registers are four groups of 16, one per
8×8 quadrant `q` (`0x0440 + 0x10*q`) **[static layout; per-field meaning partly from the
earlier hardware tests]**:

| Offset in group | Q0 | Q1 | Q2 | Q3 | Role |
| --- | --- | --- | --- | --- | --- |
| `+0x0` | `0440` | `0450` | `0460` | `0470` | reference selection (see 4.3 for PSP-1000) |
| `+0x1` | `0441` | `0451` | `0461` | `0471` | prediction direction |
| `+0x2..+0x9` | `0442..0449` | `0452..0459` | `0462..0469` | `0472..0479` | 4 sub-blocks × (L0 even, L1 odd) MVs |
| `+0xa` | `044a` | `045a` | `046a` | `047a` | luma weights |
| `+0xb` | `044b` | `045b` | `046b` | `047b` | chroma weights, L0 |
| `+0xc` | `044c` | `045c` | `046c` | `047c` | chroma weights, L1 |

PR #68 found that Slim keeps all four quadrants' references in `0x0440` + `0x0450`.
That matches Sony writing `0x0440`/`0x0450` per MB from Bank-5 outputs `0x0530`/`0x0531`
(`me_t2img 0x8836cf4c`). Sony never writes `0x0460`/`0x0470` per MB.

## 4. PSP-1000 (`meimg`) differences that matter for MC

Registers used by only one driver **[static]**:

- only `meimg`: `0x0407..0x0412`, `0x0544`, `0x0545`;
- only `me_t2img`: `0x0328`, `0x0338`, `0x0339`, `0x033e`, `0x0340..0x0344`,
  `0x034f`, `0x0364`, `0x0547`, `0x0548`, `0x0550`, `0x0551`.

### 4.1 Reference pictures are explicit addresses, not base + step

Slim (`me_t2img 0x88367170`) writes four DPB registers:
`0x0403/0x0404` = luma base/step, `0x0405/0x0406` = chroma base/step. The hardware
then derives each slot's address from its index.

The PSP-1000 driver programs **16 address registers** instead
(`meimg 0x8833a4e8`, caller `0x88339e84`) **[static]**:

```text
8833a52c  lw t2,0x00(s2) ; avc_wr 0x0403   s2 = 16-word ref array
8833a534  lw t1,0x08(s2) ; avc_wr 0x0404
...       (even words 0x00..0x38 -> 0x0403..0x040a)
8833a56c  lw t9,0x04(s2) ; avc_wr 0x040b
...       (odd words 0x04..0x3c -> 0x040b..0x0412)
8833a5ac  lineptr[0,2,1,3] -> 0x0413..0x0416
8833a5cc  out[0,2,1,3]     -> 0x0417..0x041a
```

The array comes from `0x883428b0(ctx+0x208c, array, 4)`. It walks **4 reference
pictures** (stride `0x4c`) and calls the same two fillers (`0x88340d1c`, `0x88340d48`)
that build the output picture. Each picture becomes four words `w0..w3` (buffer
pointers at picture `+0x0c`, `+0x10`, `+0x20`, `+0x24`), 16 bytes per picture.

The output picture is written as `0x0417 = w0`, `0x0418 = w2`, `0x0419 = w1`,
`0x041a = w3`. PR #68 verified the output registers on PSP-3000 as
`0x0417/0x0418` = luma even/odd rows and `0x0419/0x041a` = chroma even/odd rows.
So `w0 = Y even`, `w1 = C even`, `w2 = Y odd`, `w3 = C odd`, and the reference map is:

| Register | Content (k = 0..3) |
| --- | --- |
| `0x0403 + 2k` | reference k luma, even rows |
| `0x0404 + 2k` | reference k luma, odd rows |
| `0x040b + 2k` | reference k chroma, even rows |
| `0x040c + 2k` | reference k chroma, odd rows |

The word order is **[static]**. The even/odd labels are **[inferred]** from the
PSP-3000 output registers, assuming the PSP-1000 output registers mean the same.
That they use the same EDRAM address units as Slim is **[needs HW]**. (An earlier
version of this table guessed top/bottom-field labels in a different order.)

What this means:

- The PSP-1000 ASIC (or at least its driver) exposes **4 reference slots per
  picture**. Slots can sit anywhere in EDRAM with no common stride, which is more
  flexible than Slim's model. The `ref_map` binding has to be rewritten every frame.
- Slim's DPB writes would be read on the PSP-1000 as: ref0 luma even = Y base
  (correct), ref0 luma odd = Y step (wrong), ref1 luma = C base / C step, and
  `0x0407..0x0412` stale. Expect wrong references everywhere except the even rows of
  slot 0. **[inferred]** `me_avc_mc.c` now has a separate PSP-1000 path (section 6).

### 4.2 EDRAM mode (`0x0112`) and DPB sizing

- `0x0112` gets `ctx+0x3bec` (`meimg 0x88339664`), stored by the DPB allocator
  `0x88339a90`. Its caller (`0x88338cf4`) only accepts 0 or 1. The context defaults to 1
  (`0x88338f70`). Slim uses 0 or 5. **[static]**
- The allocator splits each picture across two banks **[static arithmetic;
  meaning inferred]**:
  - luma per bank = `round_up(w_even_mbs*16 * h / 2, 1 KB)`;
  - chroma per bank = `round_up(… / 4, 1 KB)`;
  - slots = `2 * refs + 2` (at most 8, so `refs` ≤ 3);
  - 16 KB of line buffers (`0x0413..0x0416`).
  - With mode 0 the total must fit in 1 MB (`0x100000`). Otherwise slots are dropped
    until the total fits in 2 MB (`0x200000`).
- Address encoding helper `0x8833a3b8` **[static]**:
  `addr = (bits << 4) + (bank << (19 + mode))`, OR-ed with `ctx+0x3be8` when bit 18
  of the input is set.
  With mode 0, bank 1 is `+0x80000`, the same `EDRAM_BANK_STRIDE` PR #68 verified on
  PSP-3000. PR #68 never writes `0x0112`, so it relies on the reset value.
  Writing `0x0112 = 0` explicitly is the safe choice on PSP-1000. **[needs HW]**

### 4.3 Reference selection: one register on PSP-1000

Per MB, the old driver writes only `0x0440`, copied from Bank-5 output `0x0525`
(`meimg 0x8833e5f0 → 0x8833e64c`). It never writes `0x0450` per MB. Slim copies
`0x0530 → 0x0440` and `0x0531 → 0x0450`. **[static]**

The raw ref-index word used for weight lookup tells the same story:

- PSP-1000: one register, `0x052c`. Eight 3-bit fields at **nibble** positions:
  Q*n*.L0 at bit `8n`, Q*n*.L1 at bit `8n+4` (`meimg 0x8833e9b0..0x8833ea4c`). **[static]**
- Slim: two registers, `0x0535`/`0x0536`. 5-bit fields:
  Q0.L0, Q0.L1, Q1.L0, Q1.L1 in `0x0535` and Q2/Q3 in `0x0536`
  (`me_t2img 0x8836d2a0..0x8836d334`). **[static]**

So the PSP-1000 `0x0440` most likely holds all four quadrants as nibbles, each
`(slot << 1) | field` with slot 0..3. The nibble order is probably the same as `0x052c`:

```c
/* PSP-1000 candidate, to be probed: q = 0..3, list = 0 (L0) / 1 (L1) */
reg0440 |= ((slot << 1) | field) << (8 * q + 4 * list);
```

This is **[inferred]**, but the code format is backed by Sony's reference tables
**[static]**. Per slice, `meimg` writes `0x0544` (L0) and `0x0545` (L1) from a table
it builds at `0x8833a624`:

- frame pictures: one word per list, **8 entries of 4 bits**, entry k at bits
  `4k..4k+3` (ref_idx 0 lowest). Each entry is byte 1 of reference k's list entry
  (entries `0x24` bytes apart at `0x8818b138`, lists `0x120` apart);
- field pictures: the same byte `b` expands to the pair `b, b + 1`, one byte per frame
  reference, so `b` is even and `b + 1` is the other parity.

So the hardware reference code is `(slot << 1) | parity` in a 4-bit field, the same
code PR #68 writes into the Slim's byte fields. The MV predictor turns the per-quadrant
ref_idx (raw `0x052c`, same nibble positions) into codes through these tables and
outputs `0x0525`, which `meimg 0x8833e64c` copies into `0x0440` unchanged. What static
analysis cannot show is that the hardware keeps the quadrant positions through that
lookup; probe 4 in section 7 settles it.

## 5. Weighted prediction: register format (both drivers)

PR #68 falls back to software for explicit weights that are not unit, and for implicit
weights other than 32/32. Sony's driver shows how to hand both to the hardware.

### 5.1 Mode register `0x043f` **[static]**

| Value | When Sony writes it |
| --- | --- |
| `3` | default, unweighted and implicit bi-prediction (`0x8836d08c`) |
| `7` | explicit weighting: P slice with `weighted_pred_flag = 1`, or B slice with `weighted_bipred_idc = 1` (`0x8836d394`, `meimg 0x8833eab0`) |

### 5.2 Weight words (`0x04qa`, `0x04qb`, `0x04qc`) **[static]**

The `pred_weight_table` entry parser (`me_t2img 0x88368e24`) stores:

```text
luma entry   (per ref, per list) = (luma_offset  & 0xff) << 8 | (luma_weight  & 0xff)
chroma entry (per ref, per list) = (Cr_offset & 0xff) << 24 | (Cr_weight & 0xff) << 16
                                 | (Cb_offset & 0xff) << 8  | (Cb_weight & 0xff)
absent flag -> luma weight = 1 << luma_log2_weight_denom, offset 0
               chroma      = (1 << chroma_log2_weight_denom) * 0x00010001
               (denominator 7 is stored as 0x7f instead of 128)
```

Per quadrant q, with `r0`/`r1` the quadrant's L0/L1 reference indices:

```text
0x04qa = (luma_L1[r1] << 16) | luma_L0[r0]
0x04qb = chroma_L0[r0]
0x04qc = chroma_L1[r1]
0x043f = 7
```

This matches the Slim block at `0x8836d394` and the PSP-1000 block at `0x8833eab0`.
For single-list quadrants Sony still loads both tables.

**Implicit bi-prediction** (`weighted_bipred_idc = 2`, B slice; table built at
`me_t2img 0x8836b9e4`) **[static]**:

```text
tb, td clipped to [-128, 127]               (Allegrex max/min at 0x8836ba00/10)
tx = (16384 + |td|/2) / td ; DSF = (tb*tx + 32) >> 6
if DSF>>2 is outside [-64, 128], or the reference is long-term: word = 0x2020
else w1 = DSF >> 2, w0 = 64 - w1, word = (w1 << 8) | w0
0x04qa = 0x04qb = 0x04qc = word   (0x043f stays 3)
```

So in mode 3 the low 16 bits are `(w1 << 8) | w0`. The default `0x0101` is the
"weight 1 / 1" case, and writing `0x0000` zeroes the prediction, as observed on
hardware.

For FFmpeg, `implicit_weight[ref0][ref1][field]` is `w0`, so
`word = ((64 - w0) << 8) | w0`.

### 5.3 Slice register `0x0401` (`me_t2img 0x88369064..0x88369140`) **[static]**

| Bits | Source |
| --- | --- |
| 0 | `field_pic_flag` (slice header `+0x0c`) |
| 1 | `bottom_field_flag` (slice header `+0x0d`) |
| 2–3 | `MbaffFrameFlag` (`ctx+0x92`, see 8.1) |
| 4–7 | `luma_log2_weight_denom` (slice `+0x36`) |
| 8–11 | `chroma_log2_weight_denom` (slice `+0x37`) |
| 16–20 | `chroma_qp_index_offset & 0x1f` (PPS `+0x0b`) |
| 24 | implicit bi-prediction; when set, bits 4–11 are forced to `0x55` (denominator 5 = log2 64) |

The PPS field offsets were confirmed against the PPS parser at `0x88367bcc`. Its call
sequence matches the H.264 syntax exactly (+7 `weighted_pred_flag`,
+8 `weighted_bipred_idc`, +0xb `chroma_qp_index_offset`).

Corrections to the current notes and code:

- The traced `0x0401 = 0x001e0000` at 480×272 is `chroma_qp_index_offset = -2`
  (x264's default), not `mb_width << 16`. The match with 30 MBs was a coincidence.
- `me_avc_mc.c` writes `0x0401 = mb_width << 16`. For 640 px (40 MBs) that sets
  `chroma_qp_index_offset = 8` plus bit 21. Neither should affect MC-only operation
  (deblocking off, no hardware residual). Write 0 for pure MC, or the real offset if
  hardware deblocking is ever tried. Enabling hardware weights needs the denominator
  and implicit fields from the table above. **[needs HW]**

## 6. Migrating PR #68's hardware MC to PSP-1000

The parts that stay as they are: the clock/power recipe, the MB loop, MV registers,
`0x0431` partition modes, the `0x0441` directions, `0x0402 = 1`, the `0x04ff` kick and
the `0x0002` completion poll (identical sites, section 3). The changes:

1. **Detect the driver family** the same way Sony does: SC side,
   `sceSysregGetTachyonVersion() > 0x004FFFFF` → Slim path, otherwise PSP-1000 path.
   Pass the result to the ME worker in the job/ring. Don't key it on `BILI_EXTENDED_FEATURES` or
   the model string.
2. **DPB programming (PSP-1000)**. Replace the `0x0403..0x0406` base/step writes with
   per-frame explicit addresses:

   ```c
   for (int k = 0; k < 4; ++k) {          /* hardware ref slot k */
       AVC_WR(0x0403 + 2 * k, y_even(ref[k]));
       AVC_WR(0x0404 + 2 * k, y_odd(ref[k]));
       AVC_WR(0x040b + 2 * k, c_even(ref[k]));
       AVC_WR(0x040c + 2 * k, c_odd(ref[k]));
   }
   ```

   `AVC_WR` takes a constant register number in the real code (it is an instruction
   immediate), so unroll this loop. Keep the output picture in `0x0417..0x041a`.
3. **At most 4 references per picture**: the union of L0 and L1 references a frame
   uses must map to hardware slots 0..3. Upload slots go anywhere in EDRAM because there
   is no stride constraint. Remove the 32 KB/16 KB step alignment on this path. Frames
   that need more than 4 distinct references fall back to software per MB, as they do
   now for uncovered cases.
4. **Reference selection**: write only `0x0440`, nibble-packed (section 4.3), once
   the probe below confirms the order. Do not write `0x0450` per MB on PSP-1000.
5. **`0x0112 = 0`** at init on PSP-1000, so bank 1 = `+0x80000` (section 4.2).
6. **EDRAM budget**: the PSP-1000 driver limits itself to 1 MB in mode 0 (two 512 KB
   banks). That is the same window PR #68 already uses (`0x002000..0x07f800` per
   bank), so the 480×272 5-slot and 640×360 3-luma-slot layouts should fit unchanged.
   Check the 12 MiB memory profile separately.
7. **Optional, both models**: send explicit and implicit weights to the hardware
   (section 5) instead of falling back. This mainly matters for x264 B-frames with
   `weightb=1`, which Bilibili encodes use heavily.

### 6.1 Implementation status

`decoder/src/me_avc_mc.c` implements steps 1-5 behind `MeAvcMcState.legacy_dpb`.
The SC sets `MefpRing.avc_legacy_dpb` from `kuKernelGetModel() == 0`, which matches
Sony's Tachyon `<= 0x004FFFFF` test, and logs `avc_mc register model=psp1000|slim`.

Custom Core now writes `0x0112 = 1` after each AVC reset on both models.
Each 1 MiB bank uses offsets `[0x2000, 0xf0000)` for pictures. The last
64 KiB hold scratch in bank 0 and are reserved for the ME stack in bank 1.
Rounding each parity plane to 512 bytes per bank gives five full slots at
640×360 and three at 852×480. One slot holds output. MBs needing references
beyond the available slots fall back to software.

The PSP-1000 binds at most four distinct references to `0x0403..0x0412`,
packs `0x0440` as nibbles and skips `0x0450` and `0x0550/0x0551`.
Compare decoded Y, Cb and Cr against software on each model with P and
B pictures. Host geometry checks cannot establish bit-exact output or
PSP-1000 memory headroom. **[needs HW]**

What static analysis settled **[static]**:

- **Reference code format**: 4-bit `(slot << 1) | parity` fields (section 4.3). Only
  the quadrant order of `0x0440` stays inferred.
- **Reference word labels**: `meimg 0x8833a5cc` and `me_t2img 0x883671a0` write the
  output picture identically (`0x0417..0x041a` = words 0, 2, 1, 3; line buffers
  `0x0413..0x0416` the same), so the PSP-3000-verified meaning carries over. The
  PSP-1000 reference words come from the same fillers.
- **Line buffers**: the PSP-1000 allocator (`0x88339a90`) adds `0x4000` bytes before
  the DPB and starts the luma region at `0x400` address units (chroma base =
  luma units × slots + `0x400`). Those are the same units PR #68 uses
  (byte offset per bank = units × 8), so Sony reserves units `0..0x400`, exactly the
  `0x0000/0x0100/0x0200/0x0300` buffers and the `0x400` luma base of `me_avc_mc.c`.
- **Custom Core on PSP-1000**: `me_wrapper` `module_start` (`0x2070`, NID
  `0xd632acdb`) boots ME mode 2, which is `meimg` on a PSP-1000. The loader only loads
  `PSP_MODULE_AV_AVCODEC`/`MPEGBASE`; mode 4 (`me_blimg`) needs utility module ID
  `0x3ff`, which WiliMini never loads. `meimg`'s witness word `0x279c1d44` selects
  Custom Core's `ME_CORE_IMG_TABLE`, which `custom_core_bridge.c` accepts, and the one
  mapped call WiliMini uses, `meCoreDcacheWritebackInvalidateAll` (`+0x7b3bc`), is a
  D-cache writeback-invalidate loop in `meimg`.

Still unverified: the quadrant order of `0x0440`, whether the bank stride and address
units behave as on PSP-3000, and everything about timing.

## 7. Hardware checks still needed (PSPLink, one experiment per boot)

Use `tools/avc-mc-probe` (PR #66) on a PSP-1000. Follow `docs/debug.md` and AGENTS.md:
`thlist` baseline, clean START exit, and a manual reboot after any ME failure.

| # | Probe | Pass criterion |
| --- | --- | --- |
| 1 | Clock recipe + `avc_rd(0x0002)`/`0x0400` on PSP-1000 | Bank `0x04xx` reports ready, as on PSP-3000 |
| 2 | 16×16 MB, `MV = (+1, 0)`, ref in slot 0 via `0x0403`/`0x0404` only | Same output as PSP-3000 `v1` |
| 3 | Two distinct refs at arbitrary non-strided addresses in slots 0 and 2; `0x0440 = 0x00000004` (slot 2, Q0.L0 nibble) | Output comes from the slot-2 picture |
| 4 | 8×8 partition (`0x0431 = 0x0030`), four refs in slots 0..3, `0x0440 = 0x06040200` (Q*n*.L0 = slot *n* under the nibble hypothesis) | Each quadrant comes from its own slot; if not, the observed mapping gives the real nibble order |
| 5 | Explicit weight: `0x043f = 7`, `0x044a = 0x00000002` (L0 weight 2, offset 0), `0x0401` luma denominator 1 | Luma equals the reference (2 / 2^1) |
| 6 | Implicit: `0x0401` bit 24 and bits 4–11 = `0x55`, `0x044a..0x044c = 0x3010` (w1 = 48, w0 = 16) | Bi-prediction equals `(16*p0 + 48*p1 + 32) >> 6` |

Probes 5–6 can run first on PSP-3000, where the rest of the path is already known to
work.

## 8. Per-MB intra-prediction and deblocking inputs (Bank `0x04xx` + `0x0580`)

Read from `me_t2img`. The PSP-1000 driver has the same sites at `meimg 0x8833f4d8..0x8833fad4`
(section 3), but its fields were not traced separately.

### 8.1 Sony's MB-info word

Each MB has an info word (`*ctx[0x260]`, neighbours via `ctx+0x264..0x27c`) **[static]**:

| Bits | Meaning | Evidence |
| --- | --- | --- |
| 0 | `mb_field_decoding_flag` (gated by `MbaffFrameFlag = ctx+0x92`) | `0x8836c7d0..0x8836c7e0` |
| 2–7 | raw `mb_type` | `0x8836c798` |
| 8 | neighbour unavailable (forces "not available") | `0x8836e390` |
| 10–15 | `coded_block_pattern`, the MB-header unit's `0x0304` result; written to `0x0432` | `0x8836e290`, `0x8836c4e0` |
| 16 | IS_INTRA: `mb_type >= {P:5, B:23, I:0}` (threshold `0x1705` by slice type) | `0x8836c758..0x8836c7b0` |
| 17 | I_PCM: set only when `mb_type == base + 25` | `0x8836e110..0x8836e13c` |
| 18–23 | `mb_qp_delta` (signed 6 bit) | `0x8836e1c0` |
| 24–25 | intra chroma prediction mode | `0x8836e2cc` |
| 26–31 | QP of this MB after the delta (mod 52) | `0x8836e1c8..0x8836e1ec` |

### 8.2 Registers

| Register | Format | Confidence |
| --- | --- | --- |
| `0x0430` | `ctx[0x4c] \| mb_y << 8 \| mb_x`; bits 16+ are the edge flags already seen in traces | [static] |
| `0x0432` | `coded_block_pattern` (MB info bits 10–15) | [static] |
| `0x0433` | `QPcur \| QP(0x264) << 6 \| QP(0x274) << 12 \| QP(0x268) << 18 \| QP(0x278) << 24`; the `0x274`/`0x278` terms only with MBAFF. For progressive: current, left, top | [static]; left/top naming [inferred] |
| `0x0434` | bit 0 = current MB field flag, bits 1–4 = neighbour field flags; 0 for progressive | [static] |
| `0x0480` | per neighbour, IS_INTRA (bits 0–3) and I_PCM (bits 4–7); neighbour order `0x264, 0x274, 0x268, 0x278` | [static] |
| `0x0481` | bits 0–15 current coded-coefficient flags (`0x0333`), 16–19 left (saved word bits 0–3), 24–27 top (saved word bits 28–31) | [static]; bit order inside the 16 flags not decoded |
| `0x0436` / `0x0437` | **intra prediction modes**, see 8.3 | [static] |
| `0x0438` | intra chroma mode; for DC (0) it is replaced by availability flags: `0x10` left, `0x20` top, `0x0c` from the second availability input | [static]; flag meaning [inferred] |

### 8.3 Correction: `0x0436`/`0x0437` and the `0x0580` engine are intra prediction, not deblocking

The current notes call `0x0436`/`0x0437` "deblocking boundary strength computed by the
`0x0580..0x058f` engine". The code says otherwise:

- **I16×16** (`0x8836dd24..0x8836dd48`): `0x0436 = Intra16x16PredMode`, `0x0437 = 0`.
  DC (2) is replaced through the nibble table `0x2456`, indexed by left/top availability,
  giving 6/5/4/2. These are FFmpeg's `DC_128_PRED8x8` / `TOP_DC_PRED8x8` /
  `LEFT_DC_PRED8x8` / `DC_PRED8x8`. Neighbour mode context is reset to `0x2222` (all DC),
  which is the spec's rule for neighbours that are not I4×4.
- **I4×4 / I8×8** (`0x8836ddfc..0x8836df54`): the `0x0580` engine is the **intra
  prediction-mode predictor**:
  - `0x0580` = left neighbour's edge modes (4-bit nibbles);
  - `0x0581` = top neighbour's edge modes;
  - `0x0582`/`0x0583` = `prev_intra_pred_mode_flag`/`rem_intra_pred_mode` words
    (`ctx+0x6c`/`0x70`);
  - `0x0584` = availability flags;
  - writing `0x0585 = 0` starts it; poll `0x0581 & 1`;
  - `0x0582`/`0x0583` then hold the 16 final 4-bit modes, which go to `0x0436`/`0x0437`.
  Edge DC modes are then fixed up 2 → `0xa` and 9 → `0xb` (`0x8836dfb8..0x8836e018`).
  These are FFmpeg's `TOP_DC_PRED` (10) and `DC_128_PRED` (11), after `LEFT_DC_PRED` (9).

The hardware therefore uses **FFmpeg's internal intra mode numbering**, so
`sl->intra4x4_pred_mode` values could be written almost directly. **[inferred from the
matching constants]**

### 8.4 What this means for hardware deblocking

The hardware derives deblocking strength itself, from IS_INTRA (`0x0480`),
coded-coefficient flags (`0x0481`), the MVs/references of the MC registers and the QPs
(`0x0433`), with filter parameters from `0x0402`. It filters in the same pass that
predicts and adds the residual.

In the current hybrid design the hardware only predicts (CBP = 0) and software adds the
residual afterwards. So the hardware would filter pixels that are not final. **In-loop
hardware deblocking therefore needs the residual to go through the hardware**, which
needs Bank `0x03xx` (see `docs/me-avc-asic-banks.md`). **[inferred]**

The only standalone option is a second pass: put the reconstructed frame in a slot, copy
it with `MV = 0`, and enable `0x0402`/`0x0480`/`0x0481`/`0x0433`. bS 4/3/2 edges would be
right. bS 1 edges (motion discontinuities) would be missed, because the hardware sees
zero motion. That is an approximation, not the H.264 filter. It is worth a quality
experiment only. **[needs HW]**

Hardware intra prediction has the same problem. It predicts from the neighbours the
hardware reconstructed itself, so it is usable only when residuals also go through the
hardware.

## 9. Open questions

- What the bottom-field registers `0x040b..0x0412` should hold for progressive
  pictures on PSP-1000. Sony fills them from the picture objects; check whether `Y_bot`
  equals `Y_top` plus one line or is ignored in frame mode.
- The bit order of the 16 coded-coefficient flags in `0x0481`. It is irrelevant to MC-only use.
- `me_sdimg` (mode 1) and `me_blimg` (mode 4) roles on old Tachyon boards. The
  `utility.prx` module IDs `0x3fe`/`0x3ff` were not resolved to module names.
- Whether the PSP-1000 ASIC itself lacks Slim's base/step DPB mode, or only Sony's old
  driver avoids it. If a probe finds Slim's mode works on PSP-1000, step 2 of section 6
  becomes unnecessary.
