# PSP ME AVC ASIC: bank-by-bank reference (6.61 firmware)

This is a reference for every register bank that Sony's 6.61 Media Engine (ME) H.264
drivers use through `avc_rd`/`avc_wr`. It covers what each unit does, how the driver
talks to it, and how the PSP-1000 (`meimg`) driver differs from the Slim/3000
(`me_t2img`) driver. The details of motion compensation (MC), weighted prediction and
the per-MB intra inputs are in `docs/me-firmware-661-avc-analysis.md`. This page links
to that document instead of repeating it.

All of this is **static analysis** of the decrypted 6.61 images, with the method and
hashes given in section 1 of the analysis document. No new hardware or emulator run was
made for this page. The tags are:

- **[static]**: the claim is read directly from Sony code;
- **[inferred]**: the claim follows from that code, but its hardware meaning is not proven;
- **[needs HW]**: the claim needs a PSPLink probe.

Addresses are `me_t2img` addresses unless they are marked `meimg`. The listings can be
regenerated with `tools/me-firmware-re/`. The firmware and the listings are not in the
repository.

## 1. Overview

| Bank | Unit | Used for |
| --- | --- | --- |
| `0x00xx` | Control | Soft reset and the completed-MB counter |
| `0x01xx` | Memory window | Main-RAM window and EDRAM mode |
| `0x02xx` | Stream DMA | Copies bitstream bytes from RAM into the bitstream unit |
| `0x03xx` | Bitstream and entropy decoding | Start-code search, an `u(n)`/`ue`/`se` bit reader for the headers, a CABAC/CAVLC MB-header decoder, CABAC/CAVLC residual decoders, and a coefficient input FIFO for software entropy decoding (`0x0380`/`0x0381`, 5.10) |
| `0x04xx` | Reconstruction | Inter prediction (MC and weighting), intra prediction, inverse transform and residual add, deblocking, writes to the DPB |
| `0x050x..0x055x` | MV predictor | Spatial/temporal MV prediction and direct modes, ref-idx handling |
| `0x058x` | Intra-mode predictor | Predicts Intra4×4 modes from `prev_intra_pred_mode_flag`/`rem_intra_pred_mode` |

Software does only two jobs in the full Sony pipeline:

- it parses the SPS, PPS, slice header and SEI through the Bank 3 bit reader;
- it carries the neighbour context between the units, one MB at a time.

**Coefficients never pass through software** **[static]**: the residual decoders write
them straight to the reconstruction unit. Only the coded-block-flag (CBF) words come back
to the driver.

### 1.1 Common protocol

Every unit uses the same handshake **[static]**:

1. Poll the unit's status register until bit 0 is set. The driver tries up to
   `0x1000` times, then calls the timeout handler `0x88368f70(code)`.
2. Write the inputs.
3. Write the unit's "start" register, normally with 0.
4. Poll its "done" register, read the outputs, then read the start register again to
   dequeue the result.

Several units are pipelined. For example, the MB-header unit and the residual unit each
accept the next MB before software has read the previous result.

The timeout and error codes of `0x88368f70` show which register is polled for each unit:

| Code | Register polled / condition | Code | Register polled / condition |
| --- | --- | --- | --- |
| 1 | `0x0300` MB header ready | `0xb` | `0x0580` intra-mode predictor ready |
| 2 | `0x0330` CABAC residual ready | `0xc` | `0x0581` intra-mode predictor done |
| 3 | `0x0301` MB header done | `0xd` | `0x0200` stream DMA |
| 4 | `0x0331` CABAC residual done | `0xe` | `0x0500` MV predictor ready |
| 6 | `0x0350` bitstream unit | `0x10` | `0x0502` MV predictor done |
| 7 | `0x0360` bit reader | `0x12` | `0x0337` residual error flag |
| 8 | `0x0361` bit reader result | `0x13` | `0x0364` bit reader error |
| 9 | `0x0370` start-code search | `0x16` | `0x033e` CAVLC residual ready |
| `0xa` | `0x0400` reconstruction ready | `0x18` | `0x0380` coefficient FIFO (`me_blimg` only) |
| | | `0x15`, `0x17` | not found in the AVC path |

## 2. Bank `0x00xx`: control **[static]**

- `0x0000`: soft reset. Sony writes a non-zero value (1) and then 0 at `0x88300894`,
  `0x883008e8`, `0x88300954` and `0x88300988`, around clock changes and the
  decoder's reset.
- `0x0002`: completed-MB progress. It is read while the driver drains the pipeline at
  the end of a picture (`0x88369518`, `0x8836959c`).

## 3. Bank `0x01xx`: memory window **[static]**

- `0x0111 = (phys >> 22) << 16`: selects the 4 MB main-RAM window that is used for
  the DPB.
- `0x0112`: EDRAM mode. It is 0 or 5 on the Slim and 0 or 1 on the PSP-1000. The DPB
  limits are in section 4.2 of the analysis document.

## 4. Bank `0x02xx`: stream DMA (`0x883670a8`) **[static]**

```text
poll 0x0200 & 1
0x0200 = source address            (helper 0x88366f64 converts the pointer)
0x0201 = ((len + 12) >> 4) + 8     (16-byte units, low 3 bits cleared)
0x0202 = 1
0x0203 = 0                         (start)
```

The DMA fills the bitstream unit in Bank 3. The driver gives it a whole NAL buffer at a
time. Software never touches the payload after the DMA, so the hardware must remove the
emulation-prevention bytes itself. **[inferred]**

## 5. Bank `0x03xx`: bitstream and entropy decoding

### 5.1 Bitstream mode `0x0350` **[static]**

| Value | Mode |
| --- | --- |
| 0 | NAL start-code search. Poll `0x0370 & 1`, then `0x0371 & 0xff` is the NAL header byte |
| 1 | RBSP header parsing through the bit reader (5.2) |
| 2 | CABAC slice data |
| 3 | CAVLC slice data (Slim driver only, see 5.7) |

### 5.2 Bit reader `0x0360..0x0364` **[static]**

```text
0x0360 = n      read u(n)
0x0360 = 0x3e   read ue(v)
0x0360 = 0x3f   read se(v)
poll 0x0361 & 1
value = 0x0362
used  = 0x0363  (bits consumed; the driver adds it to ctx+0x468)
0x0364          non-zero = error (code 0x13), Slim only
0x0360 = 0      at the end of the header
```

The SPS (`0x883674dc`), PPS (`0x88367bcc`), slice header (`0x88367d4c`) and SEI
(`0x8836869c`) parsers are ordinary C code on top of this reader. The structure offsets
they fill are in section 5 of the analysis document.

The reader offers only `u(n)`, `ue` and `se`. There is **no command that decodes a
single CABAC bin with a context software chooses** **[static: no other command values
are written]**.

### 5.3 Slice set-up (`0x8836902c`) **[static]**

```text
0x0300 = num_ref_idx_l1_active_minus1 << 5 | num_ref_idx_l0_active_minus1
0x0301 = slice_type (0 P, 1 B, 2 I) | MbaffFrameFlag << 4
       | (SliceQP & 0x7f) << 8 | cabac_init_idc << 16
0x0303 = field_pic_flag
0x0304 = 0x0305 = 0
```

`SliceQP = 26 + pic_init_qp_minus26 + slice_qp_delta`. The traced value `0x0301 = 0x2202`
is an I slice with QP 34. The driver uploads no context tables, so the hardware must initialise the CABAC contexts
from `slice_type`, `cabac_init_idc` and SliceQP. **[inferred]**

### 5.4 MB-header decoder **[static]**

This unit decodes `mb_skip_flag`/`mb_skip_run`, `mb_field_decoding_flag`, `mb_type`,
the intra modes, the CBP and `mb_qp_delta`.

The request is built at `0x8836c0a8`. Poll `0x0300`, then write:

| Registers | Input |
| --- | --- |
| `0x0302` | halfword `ctx+0x64` |
| `0x0304` / `0x0305` | field flags of neighbours A / B |
| `0x0306..0x030c` | neighbour A (pointer `ctx+0x240`): unavailable (info bit 8), skip (bit 9), `mb_type`, CBP, chroma mode, halfword `+4`, word `+8` |
| `0x030d..0x0313` | neighbour B (pointer `ctx+0x244`): same seven fields |
| `0x0314..0x0318` | previous MB in decoding order (`ctx+0x250`): unavailable, skip, `mb_type`, CBP, signed `mb_qp_delta` |
| `0x0319..0x0325` | the second MB of each pair (MBAFF only) |
| `0x0326` (`0x0327` for MBAFF) | FIFO of 16 words: the neighbours' MVD and ref-idx contexts (struct `0x254` and B `+0x38..+0x54`) |
| `0x032f` | start: 0 = CABAC, 1 = CAVLC |

The results are read at `0x8836c4e0`. Poll `0x0301`, then:

| Register | Result |
| --- | --- |
| `0x0302` | bit 0 `mb_skip_flag`, bit 1 `mb_field_decoding_flag` |
| `0x0303` | `mb_type` |
| `0x0304` | `coded_block_pattern` |
| `0x0305` | `mb_qp_delta` |
| `0x0307` / `0x0308` | the `prev_intra_pred_mode_flag`/`rem_intra_pred_mode` words that the `0x058x` predictor takes |
| `0x0309` | `intra_chroma_pred_mode` |
| `0x030a` / `0x030b` | halfword `+4` / word `+8` of the MB record |
| `0x0311`, `0x0313`, `0x0316`, `0x0317`, `0x0319`, `0x031a`, `0x031b`, `0x0321`, `0x0323`, `0x0326`, `0x0327`, `0x0329`, `0x032a`, `0x032b` | CABAC edge context: saved to struct `0x25c` and the current MB record `+0x38..+0x54` for use by the next MBs |
| `0x032f` | read to dequeue |

On the skip path the driver masks the info word with `0xfc030303` (it keeps the QP,
the field flags and the skip/unavailable bits).

The Slim driver also has a snapshot routine (`0x883696d4`) that reads all of
`0x0300..0x032b` into `ctx+0x2528..` from the MV-predictor path. `0x0328` is read only
there **[static]**; what it is used for is not resolved.

### 5.5 Sony's MB info word

This is the per-MB word that the driver keeps and passes between the units
**[static]**:

| Bits | Field |
| --- | --- |
| 0 | `mb_field_decoding_flag` |
| 2–7 | `mb_type` |
| 8 | unavailable |
| 9 | skipped |
| 10–15 | `coded_block_pattern` |
| 16 | IS_INTRA (threshold `0x1705` by slice type) |
| 17 | I_PCM (`mb_type == base + 25`) |
| 18–23 | `mb_qp_delta` |
| 24–25 | intra chroma mode |
| 26–31 | QP |

The words `+0x10`/`+0x14` hold the CBF flags (5.6). `+0x38..+0x54` hold the
CABAC/CAVLC neighbour context.

### 5.6 CABAC residual decoder **[static]**

The request is built at `0x8836c3c8`. Poll `0x0330`, then:

```text
0x0330, 0x0331 = neighbour A CBF words (+0x10, +0x14)
0x0332, 0x0333 = neighbour B CBF words
0x0334..0x0337 = second neighbours (MBAFF)
0x033f = 0                          (start)
```

For an MB without residual the driver sends a "zero packet": `0x0332 = 0x0333 = 0`,
`0x033f = 0`.

The results are read at `0x8836bf5c`. Poll `0x0331`, then:

- `0x0332` / `0x0333`: this MB's CBF words. The low 16 bits of `0x0333` are the luma
  4×4 flags; these also go to `0x0481`.
- `0x0336`: status.
- `0x0337`: non-zero means a decoding error (code `0x12`).
- `0x0338` / `0x0339` (Slim only): read, then discarded.
- Read `0x033f` to dequeue.

The coefficients go straight to the reconstruction unit.

### 5.7 CAVLC residual decoder (Slim only) **[static]**

The request is built at `0x8836b778` / `0x8836b8d0`. Poll `0x033e`, then:

```text
0x0341, 0x0342 = neighbour A/B total_coeff context (record +0x38)
0x0343, 0x0344 = second neighbours (MBAFF)
0x0340 = 2-bit class per neighbour, from table 0x3231:
         0 unavailable, 1 normal, 2 I_PCM, 3 skipped
0x034f = 0                          (start)
```

### 5.8 PSP-1000 (`meimg`) differences in Bank 3 **[static]**

- `0x0350` is written only with 0, 1 and 2. `0x032f` is written only with 0.
- `0x033e`, `0x0340..0x034f`, `0x0338`, `0x0339`, `0x0328` and `0x0364` are never used.

So Sony's PSP-1000 driver drives **only the CABAC slice-data path**. Two explanations
fit, and they are not resolved:

- the PSP-1000 silicon lacks the CAVLC units;
- the old driver handles CAVLC streams another way, or refuses them.

**[needs HW: write `0x0350 = 3` and poll `0x033e` on a PSP-1000]**

### 5.10 Coefficient input FIFO `0x0380`/`0x0381` (`me_blimg`) **[static]**

`me_blimg`, the PSP-1000 driver loaded for ME boot mode 4 (Baseline/CAVLC), **never uses
the MB-header unit or either residual decoder**. It keeps `0x0350 = 1` (header
bit-reader mode) for the whole slice, parses CAVLC in software through the bit reader,
and reads `0x0363` from 69 places. It then hands the levels to the reconstruction unit
through a FIFO that no other driver uses.

The push loop is at `0x88326a94`:

```text
for each word w in ctx+0x138 .. *(ctx+0x738):
    poll 0x0380 & 1            (up to 0x1000 tries, then error 0x18)
    0x0381 = w
last word: 0x0381 = w | 0x20000  (bit 17 = end of MB)
```

Word format, built at `0x88327094` and `0x88329708`:

| Bits | Meaning |
| --- | --- |
| 16 = 0 | low 16 bits are one signed coefficient **level** (not dequantised) |
| 16 = 1 | low bits are a **run of N zero coefficients** |
| 17 | end of the MB's token list |

- Each coded 4×4 block is sent in **reverse scan order**: first a run covering the zeros
  after the last coefficient (`16 − (total_coeff + total_zeros)`, omitted when 0), then
  level, run_before, level, … and finally a run for the remaining leading zeros. These
  are CAVLC's own syntax elements, unpacked.
- A coded 8×8 whose 4×4 block has no coefficients gets one word `0x10010` (16 zeros).
  8×8 blocks with their CBP bit clear send nothing.
- Luma blocks go first, in `luma4x4BlkIdx` order; chroma follows when CBP bits 4–5 are
  set (the chroma DC coeff_token table is used at `0x88327394`). **[the chroma order is
  inferred]**
- Per MB, the driver writes the MB registers (`0x0430`, `0x0432`, …) at `0x88326970`,
  decodes the residual (`0x88327094`), then pushes it (`0x88326a94`). Intra 4×4 modes are
  parsed in software too (`0x88327120`) and go to the `0x058x` predictor as usual.
- The levels are raw, so the hardware dequantises them with the QPs in `0x0433`.

**This is a software-to-hardware residual path.** It corrects 5.9 and the full
reconstruction study: on the PSP-1000, software can feed coefficients to Bank 4
directly. `me_t2img` does not use the FIFO, so whether the Slim silicon has it is
**[needs HW]**.

### 5.9 What Bank 3 can and cannot do for WiliMini **[static + inferred]**

- The unit decodes **Main-profile** syntax. No driver path writes or reads
  `transform_size_8x8_flag`, an 8×8 CBF or an 8×8 residual block. The MB-header
  results have no field for it, and the residual protocol has no 8×8 class.
- There is no raw-bin interface: the bit reader has only `u(n)`/`ue`/`se`, and the
  CABAC engine is reachable only through the MB-header and residual units.
- So **Bank 3 cannot offload High-Profile CABAC.** That includes the CABAC bin decoder
  on its own: no register lets software decode a single bin. **[inferred: a hidden
  mode could still exist; nothing in Sony's code uses one]**
- For Main-profile streams (the PSP's own profile), the complete hardware pipeline
  (Banks 2→3→5→4) would replace software entropy decoding, MV prediction,
  reconstruction and deblocking. Using it needs this whole MB-loop protocol, not just
  MC.
- High Profile streams can still reach this pipeline through on-device transcoding
  (CABAC to Main-profile CAVLC, with 8×8 residuals re-expressed at a low QP). See
  `docs/me-avc-full-hw-reconstruction.md`.

## 6. Bank `0x04xx`: reconstruction

See the analysis document:

- section 3.1 for the quadrant groups `0x0440 + 0x10q`;
- section 4 for the PSP-1000 DPB registers;
- section 5 for weighting and `0x0401`;
- section 8 for the per-MB intra and deblocking inputs.

In summary **[static]**:

- **Picture/slice registers**: `0x0400` is the picture size, `0x0401` holds the field,
  MBAFF, weighting and chroma QP offset fields, and `0x0402` holds the deblocking
  parameters. `0x0403..0x041a` are the DPB pointers. `0x043f` is the weighting mode.
- **Per-MB registers**: `0x0430` holds the position and edges, `0x0431` the inter
  descriptor, `0x0432` the CBP, `0x0433` the QPs and `0x0434` the field flags.
  `0x0436..0x0438` hold the intra modes. `0x0440..0x047c` hold the MVs, refs and weights.
  `0x0480..0x0482` hold the neighbour flags.
- **Start**: write `0x04ff = 1`, after polling `0x0400 & 1`.
- Deblocking runs in the same pass as prediction and the residual add. It cannot run on
  its own (analysis document, 8.4).

## 7. Bank `0x050x..0x055x`: MV predictor **[static]**

Slice set-up:

```text
0x0500 = field_pic_flag
0x0501 = slice_type | MbaffFrameFlag << 4
0x0550, 0x0551 = 8 writes each: L0/L1 reference tables (ctx 0x3cf740 / +0x20)   (Slim only)
```

Per MB (`0x8836c744`): the driver writes the neighbour MVs and refs to
`0x0502..0x0523` and `0x0546..0x0548`. `0x4000` is the "MV not available" sentinel. It
then issues a command to `0x054f`:

| `0x054f` | Use | Site |
| --- | --- | --- |
| 2 | Inter MB: predict MVs (spatial/temporal direct included) | `0x8836ccb8` |
| 1 | Intra MB or MB without motion: only record zero motion for later neighbours | `0x8836b4a4`, `0x8836dd80` |
| 0 | After the MVD path `0x883697f0` (below) | `0x8836d468` |

The MVD path `0x883697f0`:

1. Read the four outputs per quadrant: L0 in `0x0503..0x0512`, L1 in `0x0513..0x0522`,
   plus `0x0535`/`0x0536`.
2. Load the 32 decoded MVD and ref words from `ctx+0x24a8..0x2524` into
   `0x0524..0x0543`.
3. Write `0x0546 = 0xff` and `0x054f = 2`.
4. Poll `0x0502`.

Outputs to Bank 4:

- `0x0523` → `0x0482`;
- `0x0525` → `0x0440` (refs);
- `0x0528..0x052c` and `0x0530..0x0536` → the quadrant direction, MV and ref words
  (`0x0441`, `0x0450`, ...);
- `0x052c` is the nibble-packed ref-idx word: quadrant n L0 at bit 8n, L1 at bit 8n+4.

PSP-1000 differences:

- `meimg` has no `0x0547`, `0x0548`, `0x0550` or `0x0551`;
- `meimg` uses `0x0544`/`0x0545` instead;
- on `meimg`, `0x0440` is fed only from `0x0525` (analysis document, 4.3).

## 8. Bank `0x058x`: intra-mode predictor **[static]**

```text
0x0580 = left neighbour edge modes (4-bit)
0x0581 = top neighbour edge modes
0x0582, 0x0583 = prev_intra_pred_mode_flag / rem_intra_pred_mode words (MB header 0x0307/0x0308)
0x0584 = availability
0x0585 = 0                       (start)
poll 0x0581 & 1
0x0582, 0x0583 = 16 final Intra4x4 modes (FFmpeg numbering) -> 0x0436 / 0x0437
```

See section 8.3 of the analysis document for the DC fix-ups.

## 9. Full MB loop (Sony's order) **[static]**

```text
per slice: 0x0350=1, parse the header with 0x036x; 0x030x slice set-up; 0x0500/0x0501
           (+0x0550/0x0551); 0x0400..0x0402; 0x043f; 0x0350 = 2 (CABAC) or 3 (CAVLC)
per MB:    MB header (0x0300..0x032f)  ->  info word, neighbour context
           intra: 0x058x predictor (I4x4) or mode table (I16x16); 0x054f = 1
           inter: MVD path, 0x054f = 2 -> 0x0503..0x0536
           residual (0x0330..0x033f or 0x0340..0x034f), or the zero packet
           0x0430..0x0482  ->  0x04ff = 1
end:       drain (0x0002), stream DMA 0x0200..0x0203 for the next NAL
```

## 10. Register inventory

Generated from the `avcscan.py` JSON for both images. "RW 2/1" means the register is both read and written, with 2 read sites and 1 write site in
the driver. "—" means the register is not used by that image. Ranges are
folded where the per-register meaning is covered above or in the analysis document.

### Bank 0x00 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0000` | soft reset: write 1 = hold, 0 = release | W 0/5 | W 0/5 |
| `0x0002` | completed-MB progress counter (polled while draining) | R 2/0 | R 1/0 |

### Bank 0x01 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0111` | main-RAM 4 MB window `(phys >> 22) << 16` | W 0/1 | W 0/1 |
| `0x0112` | EDRAM mode (Slim 0/5, PSP-1000 0/1) | W 0/1 | W 0/1 |

### Bank 0x02 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0200` | DMA: read bit0 = idle; write = source address (helper `0x88366f64`) | RW 1/1 | RW 1/1 |
| `0x0201` | DMA length, 16-byte units rounded up to 8 | W 0/1 | W 0/1 |
| `0x0202` | DMA flags (Sony writes 1) | W 0/1 | W 0/1 |
| `0x0203` | DMA start (write 0) | W 0/1 | W 0/1 |

### Bank 0x03 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0300` | slice: `num_ref_idx_l1_active_minus1 << 5 \| l0`; read bit0 = MB-header unit ready | RW 2/1 | RW 2/1 |
| `0x0301` | slice: `slice_type \| Mbaff << 4 \| SliceQP << 8 \| cabac_init_idc << 16`; read bit0 = MB header done | RW 1/1 | RW 1/1 |
| `0x0302` | in: `ctx+0x64`; out: bit0 `mb_skip_flag`, bit1 `mb_field_decoding_flag` | RW 1/1 | RW 1/1 |
| `0x0303` | in: `field_pic_flag` (slice) / field flag; out: `mb_type` | RW 1/2 | RW 1/2 |
| `0x0304` | in: A field flag; out: `coded_block_pattern` | RW 1/3 | RW 1/2 |
| `0x0305` | in: B field flag; out: `mb_qp_delta` | RW 1/3 | RW 1/2 |
| `0x0306` | in A: unavailable | W 0/1 | W 0/1 |
| `0x0307` | in A: skip; out: prev_intra_pred_mode word 0 | RW 1/1 | RW 1/1 |
| `0x0308` | in A: `mb_type`; out: prev_intra_pred_mode word 1 | RW 1/1 | RW 1/1 |
| `0x0309` | in A: CBP; out: `intra_chroma_pred_mode` | RW 1/1 | RW 1/1 |
| `0x030a` | in A: intra chroma mode; out: MB halfword `+4` | RW 1/1 | RW 1/1 |
| `0x030b` | in A: halfword `+4`; out: MB word `+8` | RW 1/1 | RW 1/1 |
| `0x030c` | in A: word `+8` | RW 1/1 | W 0/1 |
| `0x030d` | in B: unavailable | RW 1/1 | W 0/1 |
| `0x030e` | in B: skip | RW 1/1 | W 0/1 |
| `0x030f` | in B: `mb_type` | RW 1/1 | W 0/1 |
| `0x0310` | in B: CBP | RW 1/1 | W 0/1 |
| `0x0311` | in B: chroma mode; out: edge context word | RW 2/1 | RW 1/1 |
| `0x0312` | in B: halfword `+4` | RW 1/1 | W 0/1 |
| `0x0313` | in B: word `+8`; out: edge context word | RW 2/1 | RW 1/1 |
| `0x0314` | in prev MB: unavailable | RW 1/1 | W 0/1 |
| `0x0315` | in prev MB: skip | RW 1/1 | W 0/1 |
| `0x0316` | in prev MB: `mb_type`; out: edge context | RW 2/1 | RW 1/1 |
| `0x0317` | in prev MB: CBP; out: edge context | RW 2/1 | RW 1/1 |
| `0x0318` | in prev MB: `mb_qp_delta` | RW 1/1 | W 0/1 |
| `0x0319..0x032b` | MBAFF second-pair inputs / edge context outputs |  |  |
| `0x0326` | FIFO in: 16 neighbour MVD/ref context words; out: edge context | RW 2/16 | RW 1/16 |
| `0x0327` | FIFO in (MBAFF pair); out: edge context | RW 2/16 | RW 1/16 |
| `0x032f` | MB header start (0 CABAC, 1 CAVLC); read = dequeue | RW 1/2 | RW 1/1 |
| `0x0330` | CABAC residual: in A CBF word `+0x10`; read bit0 = ready | RW 2/1 | RW 2/1 |
| `0x0331` | in A CBF word `+0x14`; read bit0 = done | RW 2/1 | RW 1/1 |
| `0x0332` | in B `+0x10`; out: CBF word (`+0x10`) | RW 1/3 | RW 1/3 |
| `0x0333` | in B `+0x14`; out: CBF word (`+0x14`, low 16 = luma 4x4 flags) | RW 1/3 | RW 1/3 |
| `0x0334` | in A2 (MBAFF) | W 0/1 | W 0/1 |
| `0x0335` | in A2 (MBAFF) | W 0/1 | W 0/1 |
| `0x0336` | in B2 (MBAFF); out: status | RW 1/1 | RW 1/1 |
| `0x0337` | in B2 (MBAFF); out: error (non-zero = error 0x12) | RW 1/1 | RW 1/1 |
| `0x0338` | out (read, unused) | R 1/0 | — |
| `0x0339` | out (read, unused) | R 1/0 | — |
| `0x033e` | CAVLC residual: bit0 = ready | R 2/0 | — |
| `0x033f` | CABAC residual start (write 0); read = dequeue | RW 2/2 | RW 2/2 |
| `0x0340` | CAVLC: 2-bit nA/nB class per neighbour (0 n/a, 1 normal, 2 I_PCM, 3 skip) | W 0/2 | — |
| `0x0341` | CAVLC: A total-coeff context (`+0x38`) | W 0/1 | — |
| `0x0342` | CAVLC: B total-coeff context | W 0/3 | — |
| `0x0343` | CAVLC: A2 (MBAFF) | W 0/1 | — |
| `0x0344` | CAVLC: B2 (MBAFF) | W 0/1 | — |
| `0x034f` | CAVLC residual start (write 0) | W 0/2 | — |
| `0x0350` | bitstream mode: 0 find start code, 1 RBSP headers, 2 CABAC, 3 CAVLC; read bit0 = ready | RW 6/7 | RW 6/6 |
| `0x0360` | bit reader command: n = u(n), 0x3e = ue(v), 0x3f = se(v); read bit0 = ready | RW 3/8 | RW 1/6 |
| `0x0361` | bit reader: bit0 = result ready | R 3/0 | R 1/0 |
| `0x0362` | bit reader: value | R 3/0 | R 1/0 |
| `0x0363` | bit reader: bits consumed (ue/se) | R 2/0 | R 1/0 |
| `0x0364` | bit reader: error (error 0x13) | R 2/0 | — |
| `0x0370` | start-code search: bit0 = found | R 1/0 | R 1/0 |
| `0x0371` | start-code search: NAL header byte | R 1/0 | R 1/0 |

### Bank 0x04 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0400` | write `ctx+0x4c6 << 8 \| ctx+0x4c4` (picture size in MBs [inferred]); read bit0 = MC/recon ready | RW 4/1 | RW 4/1 |
| `0x0401` | slice: field/bottom, MBAFF, WP denominators, `chroma_qp_index_offset`, implicit flag | W 0/1 | W 0/1 |
| `0x0402` | deblock: bits 0–1 `disable_deblocking_filter_idc`, 3–6 `slice_alpha_c0_offset_div2`, 8–11 `slice_beta_offset_div2` | W 0/1 | W 0/1 |
| `0x0403..0x041a` | DPB/line buffers (Slim base+step, PSP-1000 explicit addresses) |  |  |
| `0x0430` | MB: `ctx[0x4c] \| mb_y << 8 \| mb_x`, edge flags in bits 16+ | W 0/2 | W 0/2 |
| `0x0431` | MB word `ctx+0x4d8` (inter MB descriptor, unresolved) | W 0/2 | W 0/2 |
| `0x0432` | MB: `coded_block_pattern` | W 0/2 | W 0/2 |
| `0x0433` | MB: 6-bit QP fields; bits 6, 12, 18, 24 = neighbour QPs from info bits 26–31 | W 0/2 | W 0/2 |
| `0x0434` | field flags: bit 0 current MB, bits 1–4 neighbours (0 for progressive) | W 0/2 | W 0/2 |
| `0x0436` | intra modes 0..7 / I16x16 mode | W 0/4 | W 0/4 |
| `0x0437` | intra modes 8..15 | W 0/4 | W 0/4 |
| `0x0438` | intra chroma mode (DC → availability flags) | W 0/2 | W 0/2 |
| `0x043f` | weighted prediction mode: 3 default/implicit, 7 explicit | W 0/3 | W 0/3 |
| `0x0440..0x047c` | four quadrant groups: refs, direction, MVs, weights (see the MC/weighting doc) |  |  |
| `0x0480` | neighbour IS_INTRA (bits 0–3), I_PCM (bits 4–7) | W 0/1 | W 0/1 |
| `0x0481` | coded-coefficient flags: cur (0–15), left (16–19), top (24–27) | W 0/1 | W 0/1 |
| `0x0482` | neighbour MV context from `0x0523` | W 0/1 | W 0/1 |
| `0x04ff` | start MB reconstruction (write 1) | W 0/1 | W 0/1 |

### Bank 0x05 register inventory

| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |
| --- | --- | --- | --- |
| `0x0500` | MV predictor: write `field_pic_flag`; read bit0 = ready | RW 5/1 | RW 4/1 |
| `0x0501` | MV predictor: `slice_type \| Mbaff << 4` | W 0/1 | W 0/1 |
| `0x0502` | MV predictor per-MB flags; read bit0 = done | RW 2/1 | RW 1/1 |
| `0x0503..0x0545` | MV predictor neighbour inputs (in) / final MV, ref and direction outputs (out) |  |  |
| `0x0546` | MV predictor (Sony writes 0xff or a mask) | W 0/2 | W 0/1 |
| `0x0547` | — | W 0/1 | — |
| `0x0548` | — | W 0/1 | — |
| `0x054f` | MV predictor command: 0 / 1 intra-or-no-motion / 2 inter | W 0/5 | W 0/4 |
| `0x0550` | slice: L0 reference ID table (8 writes) | W 0/1 | — |
| `0x0551` | slice: L1 reference ID table (8 writes) | W 0/1 | — |
| `0x0580` | intra mode predictor: left edge modes; read bit0 = ready | RW 1/1 | RW 1/1 |
| `0x0581` | top edge modes; read bit0 = done | RW 1/1 | RW 1/1 |
| `0x0582` | in: prev_intra_pred_mode word 0; out: modes 0..7 | RW 1/1 | RW 1/1 |
| `0x0583` | in: word 1; out: modes 8..15 | RW 1/1 | RW 1/1 |
| `0x0584` | availability flags | RW 1/1 | RW 1/1 |
| `0x0585` | start (write 0) | RW 1/1 | RW 1/1 |
| `0x058f` | out (read) | R 1/0 | R 1/0 |

## 11. Open questions

- Error codes `0x15` and `0x17` of `0x88368f70`. No call site passes them in the AVC path.
- `0x0328`, `0x0338`/`0x0339` and `0x058f`: they are read, but the result is not used in a
  way that shows their meaning.
- `0x0431` (the inter descriptor word `ctx+0x4d8`): which bits encode the partition shape.
- Whether the PSP-1000 has CAVLC hardware (5.8).
- Whether Bank 3 has any undocumented mode for 8×8 transforms or raw bins. Sony's code
  never uses one, so a hardware probe is the only way to find out.
