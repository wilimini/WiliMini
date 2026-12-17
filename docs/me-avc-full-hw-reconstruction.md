# Can all of H.264 reconstruction run on the ME AVC hardware?

Question: beyond motion compensation (PR #68), can the PSP's AVC ASIC do *all* of the
reconstruction for WiliMini's High Profile streams? That means intra prediction,
inverse transform and residual add, deblocking and MV prediction. If not, what else
can it take over?

The answer below builds on:

- `docs/me-avc-asic-banks.md`, the per-bank protocol of the 6.61 drivers;
- `docs/me-firmware-661-avc-analysis.md`, which covers MC, weighting and the PSP-1000
  driver;
- `docs/psp-decode-optimization-journey.md`, which has the stream statistics, the
  stage profile and the `sceMpeg` measurements.

Firmware claims are **static analysis**. The residual results are **host
computations** with `tools/h264-requant/requant_check.py`. No hardware or emulator run
was made for this page. Tags: **[static]**, **[host]**, **[inferred]**, **[needs HW]**.

## 1. Short answer

> **Update: the coefficient FIFO.** Sony's PSP-1000 Baseline driver (`me_blimg`) feeds
> software-decoded coefficients straight into Bank 4 through a FIFO at
> `0x0380`/`0x0381` (banks document, 5.10). Section 2's "software cannot feed Bank 4"
> is therefore wrong, at least on the PSP-1000.
>
> The simpler design is section 6: decode CABAC in software as today, and push the
> levels into the FIFO. 8×8 blocks are re-expressed as 4×4 levels at QP 0, with no
> CAVLC writing at all. The CAVLC transcoder below stays as the fallback in case the
> Slim lacks the FIFO.

- **Not directly.** Bank 4 can only receive coefficients from Bank 3, and Bank 3 parses
  only Main-profile syntax. Software has no way to hand coefficients or pixels to the
  reconstruction unit (section 2).
- **Yes, through on-device transcoding, on the Slim.** The SC already decodes CABAC.
  If it re-encodes each slice as a **Main-profile CAVLC** slice, Sony's whole pipeline
  takes over everything after entropy decoding (Bank 2 → 3 → 5 → 4):
  - MV prediction and direct modes;
  - MC and weighting;
  - intra prediction;
  - inverse transform and residual add;
  - deblocking, if wanted.
- **The 8×8 transform is no longer the blocker** **[host]**. 15.9% of the target
  clip's MBs use the 8×8 transform. Their residual can be rewritten as 4×4-transform
  residual at QP 0–2, and the result is bit-exact. Chroma, which changes QP along with
  luma, is also exact. On six stand-in 360p clips, every one of 331,831 such MBs was
  rewritten exactly, with levels of at most 869 (section 4.5) **[host]**.
- **What remains in software:**
  - CABAC decoding (as now) plus the CAVLC re-encoding;
  - Intra 8×8 MBs (section 4.4);
  - on the PSP-1000, everything except MC, because Sony's driver there never uses
    CAVLC (section 5).

## 2. Why Bank 4 cannot be fed by software **[static; corrected, see 1 and 6]**

- No register takes a stream of coefficients or pixels. The only registers written 8
  or more times per call site group are the MB-header context FIFOs `0x0326`/`0x0327`
  (16 words each) and the bit-reader command `0x0360`.
- No buffer address is programmed for coefficients. The address registers are:
  - the DPB pointers, `0x0403..0x0412`;
  - the line buffers, `0x0413..0x0416`;
  - the output picture, `0x0417..0x041a`;
  - the stream DMA, `0x0200`.
- The AVC driver code (`0x88365500..0x88375000`) uses no memory-mapped hardware at
  all. All the EDRAM (`0x44xx`) and SC-side (`0xbcxx`) accesses in `me_t2img` lie
  outside it. So the residual decoder (`0x033x`/`0x034x`) hands the coefficients to the
  reconstruction unit internally.
- Even I_PCM samples never reach software. `0x0350` is not switched during the MB loop,
  so the bitstream unit reads the PCM bytes itself.

The units that *can* be driven on their own are therefore:

| Unit | Standalone? | Value for WiliMini |
| --- | --- | --- |
| Bank 4 inter prediction (MC and weighting) | Yes (PR #68) | Large: MC is about 50 ms/frame on the SC |
| Bank 5 MV predictor | Probably: its inputs are neighbour data and MVDs written by software | Small: CABAC does not need MVs |
| `0x058x` intra-mode predictor | Yes | Negligible |
| Bank 3 bit reader and start-code search | Yes | Negligible (headers only) |
| Bank 4 intra prediction, transform and residual add, deblocking | **No**: only with coefficients from Bank 3 | Large, but only through transcoding |

## 3. Cost model

The sampled profile in the optimisation journey covers 300 frames of the 640×360 High
Profile clip at 333 MHz. Per frame, it gives:

- CABAC MB entry: about 28 ms;
- MB reconstruction: about 62 ms, of which MC is about 50 ms;
- row deblocking: about 21 ms (production now runs with deblocking off).

These are stage estimates and do not add up exactly.

Sony's firmware decodes a 640×360 Main-profile stream in a median 5.2–5.3 ms per frame
(`sceMpegAvcDecode`). That time is on the ME and ASIC, not the SC.

With the full pipeline in hardware, the SC keeps CABAC (about 28 ms) plus the CAVLC
re-encoding (not measured yet). So the SC-side ceiling is roughly 1000 / (28 + t_enc)
FPS: **about 25–30 FPS if the re-encoding costs 5–10 ms per frame** **[inferred]**. Today
the default path runs at about 10 FPS, and m-cid reports about 30 FPS with hardware MC.
CABAC stays the bottleneck either way, and nothing in Bank 3 removes it (see the banks
document, 5.9).

## 4. The transcoding design (Slim)

### 4.1 What copies over unchanged

High Profile without the 8×8 tools is Main Profile syntax. For every MB that does not
use them, the transcoder re-writes the same syntax elements with CAVLC:

- `mb_type`, `sub_mb_type`, `ref_idx`;
- `mvd`: MV prediction is the same in both profiles, so the MVDs are valid unchanged;
- intra 4×4/16×16 modes, as `prev_intra4x4_pred_mode_flag`/`rem_intra4x4_pred_mode`;
  the predicted mode is computed by the same rule in both profiles;
- intra chroma mode, `coded_block_pattern`, I_PCM;
- coefficient **levels**.

FFmpeg's CABAC decoder stores *dequantised* coefficients. The transcoder needs the
levels, either by dividing by the known `qmul` or by storing them in a small patch.

The CAVLC `nC` contexts are computed from what the transcoder itself writes, so they
are consistent by construction.

### 4.2 8×8-transform MBs: re-expressed at a low QP **[host]**

For an MB with `transform_size_8x8_flag = 1`, the transcoder:

1. computes the exact luma residual of each 8×8 block (8×8 dequantisation and IDCT,
   both integer);
2. switches the MB to QP 0–2 with `mb_qp_delta`. QP wraps modulo 52, so any QP can be
   reached in one step; the next MB's delta restores the original QP;
3. writes four 4×4 blocks whose decoded residual is identical;
4. re-expresses the chroma residual too, because chroma QP follows luma QP.

Results from `requant_check.py --samples 200`. The input is random sparse 8×8 blocks at
original QP 22–34, or 16–40 with `--hard`:

| Luma QP | 8×8 blocks exact | 4×4 exact at first guess | Largest level |
| --- | --- | --- | --- |
| 0 | 200/200 (hard: 200/200) | 91% (hard: 92%) | 309 (hard: 4572) |
| 1 | 200/200 (hard: 200/200) | 82% | 282 (hard: 4158) |
| 2 | 200/200 (hard: 199/200) | 70% | 247 |
| 3 | 150/200 | 53% | 221 |

| Chroma QP | MB chroma planes exact |
| --- | --- |
| 0 | 100/100 |
| 1 | 100/100 |

- The **first guess** is the standard forward transform and quantisation, with no
  search. Every miss seen was within 2 in total over the block, and a small ±1 search
  fixes it.
- **Level range.** Main Profile limits `level_prefix` to 15, so a CAVLC level is at most
  about 2063–2528 in size, depending on `suffixLength`. Realistic blocks stay far
  below that (≤ 309). The `--hard` set exceeds it at every QP tested, 0–3: its largest
  level is 4572 at QP 0 and still 3267 at QP 3. Levels only halve for every +6 in QP,
  and exactness already drops at QP 3. So raising the QP is not a general fix. For a
  block whose levels do not fit, there are two choices:
  - exact (inter MBs, deblocking off): send the MB with its prediction only (CBP 0),
    and add its residual in software after the frame. This is the same repair step as
    for Intra 8×8 (4.4);
  - approximate: re-express it at a QP where the levels fit, and accept a pixel error
    that carries into the following frames until the next IDR.
- **Real-stream check:** see 4.5. On six stand-in clips, no MB reached the level limit
  and no MB needed a fallback.

### 4.3 Deblocking

- **Off** (`disable_deblocking_filter_idc = 1` in every transcoded slice). The output
  is then bit-exact with today's production setting `SKIP_LOOP_FILTER=48` (deblocking
  off), apart from the Intra 8×8 MBs (4.4). Hardware deblocking still costs nothing on
  the SC.
- **On (better quality, approximate).** MBs without the 8×8 tools are filtered exactly.
  Around re-expressed MBs **[inferred from the filter tables]**:
  - their internal 4-pixel edges stay unfiltered, which is correct. Both sides have
    QP 0–2, so `indexA ≤ 14` even with the maximum `FilterOffsetA` of 12, and α = 0;
  - their internal 8-pixel edges also stay unfiltered, which is wrong;
  - their external edges are filtered with the lower average QP, so more weakly.

  This is still closer to the real decoder than deblocking off, but the differences
  propagate through the reference frames until the next IDR.

### 4.4 Intra 8×8 MBs

Intra 8×8 prediction (its filtered reference samples and its modes) does not exist in
Main Profile. Writing an equivalent I4×4 or I_PCM MB would need the final pixels of the
neighbours, which the hardware produces only after the slice has been sent. Options:

- **I frames:** decode them in software as today. Then upload them to the hardware DPB,
  which PR #68 already does for references (`upload_ref_slot`).
- **P/B frames:** send a placeholder (I16×16 DC, CBP 0). It keeps the MB intra for MV
  prediction and `nC`. After the frame, software reconstructs the Intra 8×8 MBs, in
  raster order, from the final pixels. It also redoes any intra MB that predicted from a
  placeholder, and so on along that chain. Inter MBs never read pixels from the same
  picture, so this cascade stays within intra MBs. That only works with deblocking off.
- How often Intra 8×8 occurs in P/B frames decides whether this is cheap. On the
  stand-in clips, 0.07–6.8% of P/B MBs need this repair (4.5).

### 4.5 Measured on stand-in clips **[host]**

The Bilibili corpus (`benchmarks/bilibili/`) could not be downloaded from the
analysis machine: Bilibili's API answers HTTP 412 to it. So these numbers come from
open sources encoded the way Bilibili's 360p streams look: 640×360 High Profile x264,
a 500 kbps target (410–485 kbps actual), 3 B-frames with pyramid, 8×8 transform, flat matrices,
`chroma_qp_offset = -2`, keyint 250. They were measured with
`tools/h264-requant/` (an FFmpeg 6.1.2 per-MB dump plus `mbstats.py`). The dump's
residuals matched FFmpeg's own IDCT on all 101 million checked pixels.

| Clip (source, x264 preset, refs) | Inter MBs with 8×8 transform | Exact at QP 0 (QP 1) | Largest level | P/B MBs needing repair | Worst P/B picture | All MBs in software |
| --- | --- | --- | --- | --- | --- | --- |
| Xiph `old_town_cross`, medium, 3 | 23,849 | 100% (0) | 486 | 0.08% | 1.2% | 0.88% |
| Xiph `old_town_cross`, slow, 5 | 17,739 | 100% (0) | 595 | 0.07% | 1.3% | 0.87% |
| Xiph `park_joy`, medium, 3 | 31,943 | 100% (0) | 869 | 1.57% | 58.2% | 2.35% |
| Xiph `park_joy`, slow, 5 | 24,259 | 100% (0) | 845 | 1.05% | 43.3% | 1.84% |
| Sintel trailer, medium, 3 | 136,655 | 99.99% (7) | 740 | 6.81% | 84.0% | 7.97% |
| Sintel trailer, slow, 5 | 97,388 | 99.99% (5) | 834 | 6.26% | 79.1% | 7.51% |

How to read the columns:
- **P/B MBs needing repair**: Intra 8×8 MBs in P/B pictures, plus intra MBs that
  predict from them, directly or through other intra MBs.
- **All MBs in software**: those repairs, plus every I picture that contains Intra 8×8.
  All the I pictures here did, so I pictures run in software.

What the measurement shows:
- **8×8 re-expression is not a problem in practice.** Every inter MB with the 8×8
  transform was exact. 12 needed QP 1 instead of 0. The largest level, 869, is far
  under the CAVLC limit of 2063.
  - The chroma step needs the slower search (`requant_chroma_strong`) for about 0.1% of
    MBs. The plain greedy search missed them.
- **Intra 8×8 decides the cost.** Camera clips need software for about 1–2.4% of MBs.
  The Sintel trailer (many scene cuts) needs about 8%.
  - The average is low, but single P pictures at scene cuts are up to 84% intra. Those
    pictures cost about as much as software decoding, so the player needs enough frame
    buffering to absorb them.
- **Not measured:** the cost of writing CAVLC, and the real Bilibili streams, whose
  encoder settings and scene-cut behaviour may differ. Run `benchmark.py collect` on a
  machine Bilibili accepts, then `tools/h264-requant/` on the 20 clips.

### 4.6 Reference frames and the DPB

The clip uses **6 reference frames**. With chroma, PR #68's EDRAM layout fits about 3
slots of 640×360.

Sony's drivers can put the DPB in a **4 MB main-RAM window** **[static + inferred]**:

- `0x0111 = (phys >> 22) << 16` selects the window.
- In `meimg`, the address helper `0x8833a3b8` computes the bank stride as
  `1 << (19 + mode)`: 512 KB in mode 0 (EDRAM) and 1 MB in mode 1. Four 1 MB banks fill
  the 4 MB window.
- Buffer words with bit 18 set get the window base `ctx+0x3be8` OR-ed in.
  `0x8833a324` tests whether an address lies inside that window.
- The Slim driver uses `0x0112` modes 0, 1, 4 and 5. `ctx+0x8304` is mapped 2 → 4 and
  3 → 5 at `0x88366154..0x88366170`.

A 640×368 frame (YUV 4:2:0) is about 353 KB, so about 11 pictures fit in 4 MB. If mode 1
works as inferred, it also avoids PR #68's copies into EDRAM. **[needs HW]**

### 4.7 Which driver runs the hardware

- **`sceMpegAvcDecode` (Sony's driver).** It needs no new ME code, and its speed has
  been measured. But its DPB is opaque, which makes the Intra 8×8 fix-ups and
  software-decoded I frames hard to fit in. Its DPB allocator (`2 * refs + 2 ≤ 8` in
  `meimg`) also suggests at most 3 references. It is good for a proof of concept on
  6-ref-free test streams.
- **Our own MB loop on the ME.** This follows the protocol in the banks document,
  sections 1.1 and 9. It controls the DPB, the slice boundaries and the fix-ups, and it
  can run the transcoded stream one slice at a time. It needs more work, and it is the
  real target.

## 5. PSP-1000

The FIFO (section 6) makes the PSP-1000 the *better* first target for the direct design,
because Sony's `me_blimg` already uses it there. What follows applies only to the
transcoding design.

Sony's `meimg` never writes `0x0350 = 3` or `0x032f = 1`, and it never touches the
CAVLC residual unit (banks document, 5.8). If the PSP-1000 silicon really lacks CAVLC,
the transcoder would have to write CABAC, which costs about as much as decoding it. Then
transcoding brings little, and PSP-1000 should stay on the MC-only path. The CAVLC probe
in the banks document settles this. **[needs HW]**

## 6. Direct design: CABAC in software, levels into the FIFO

This uses the FIFO from banks document 5.10. Per MB, software:

1. decodes CABAC (FFmpeg, as today) to get `mb_type`, MVs or MVDs, intra modes, CBP,
   QP and levels;
2. for an inter MB with the 8×8 transform, re-expresses each 8×8 block's residual as
   four 4×4 blocks at QP 0 (4.2 and 4.5: exact on all 331,831 stand-in MBs), and
   rewrites the chroma at chroma QP 0;
3. programs Bank 4 (and optionally Bank 5 for MV prediction): `0x0430..0x0438`,
   `0x0440..0x047c`, `0x0480..0x0482`, CBP in `0x0432` and QPs in `0x0433`;
4. pushes the levels as run/level tokens into `0x0381`;
5. starts the MB with `0x04ff`.

The hardware then does the dequantisation, the inverse transform, the residual add and
intra prediction. It can also deblock.

Compared with the transcoder:
- no CAVLC writer and no bitstream DMA;
- no dependency on Bank 3 parsing, so no Main-profile syntax limits beyond Bank 4's;
- it runs on the PSP-1000, where Sony's own driver proves the FIFO exists. The Slim
  needs a probe.
- What remains: CABAC on the SC, Intra 8×8 in software (4.4), and the DPB size (4.6).

It fits PR #68's design: the same ME-side MB loop that now drives MC with CBP = 0
would set CBP and push the residual.

**First device probe** (one experiment per boot):
1. Start from the PR #68 MC probe: one inter MB, MV 0, a known reference.
2. Set CBP = 1 (top-left 8×8 coded) and the QP in `0x0433`. Push one 4×4 block with a
   single DC level, then `0x10010` for its three empty siblings, with the end bit on
   the last word.
3. Expect `prediction + (DC dequantised and inverse transformed)` in the top-left 4×4,
   and the prediction elsewhere.
4. Repeat with an AC level, to confirm the reverse scan order.
5. On the Slim, the same probe answers whether `0x0380`/`0x0381` exists.

## 7. Next steps (in order)

0. **Device: the FIFO probe of section 6** on a PSP-1000 (and on a Slim to check the
   FIFO exists). This decides between the direct design and the transcoder.
1. **Host: measure real streams.** Done on six stand-in clips (4.5). Still open:
   - the 20-clip Bilibili corpus;
   - timing a C CAVLC writer.
2. **Host: transcoder proof of concept.** Write Main-profile CAVLC slices, with
   deblocking off and Intra 8×8 MBs as I_PCM taken from the host decode. Decode them
   with FFmpeg and compare with the original decoded with `skip_loop_filter`. They
   should be bit-exact.
3. **PSP: run the transcoded stream through `sceMpegAvcDecode`.** Use a test clip with
   3 references or fewer, and reuse the existing `sceMpeg` probe. This proves that the
   hardware accepts the stream and reconstructs it exactly.
4. **Probes (one per boot, see the banks document):**
   - Slim: main-RAM DPB mode 1;
   - PSP-1000: whether CAVLC hardware exists.
5. **Our own ME MB loop**, if steps 1–3 hold up.
