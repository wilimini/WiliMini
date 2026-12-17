#!/usr/bin/env python3
"""Print the per-bank register inventory table of docs/me-avc-asic-banks.md.

Usage: regtable.py T2_REGS_JSON MEIMG_REGS_JSON BANK   (BANK = 00..05)
The JSON files come from avcscan.py on me_t2img.img and meimg.img.
"""
import json,sys
t2=json.load(open(sys.argv[1])); m=json.load(open(sys.argv[2]))
L={
'0000':'soft reset: write 1 = hold, 0 = release','0002':'completed-MB progress counter (polled while draining)',
'0111':'main-RAM 4 MB window `(phys >> 22) << 16`','0112':'EDRAM mode (Slim 0/5, PSP-1000 0/1)',
'0200':'DMA: read bit0 = idle; write = source address (helper `0x88366f64`)','0201':'DMA length, 16-byte units rounded up to 8','0202':'DMA flags (Sony writes 1)','0203':'DMA start (write 0)',
'0300':'slice: `num_ref_idx_l1_active_minus1 << 5 \\| l0`; read bit0 = MB-header unit ready','0301':'slice: `slice_type \\| Mbaff << 4 \\| SliceQP << 8 \\| cabac_init_idc << 16`; read bit0 = MB header done',
'0302':'in: `ctx+0x64`; out: bit0 `mb_skip_flag`, bit1 `mb_field_decoding_flag`','0303':'in: `field_pic_flag` (slice) / field flag; out: `mb_type`',
'0304':'in: A field flag; out: `coded_block_pattern`','0305':'in: B field flag; out: `mb_qp_delta`',
'0306':'in A: unavailable','0307':'in A: skip; out: prev_intra_pred_mode word 0','0308':'in A: `mb_type`; out: prev_intra_pred_mode word 1','0309':'in A: CBP; out: `intra_chroma_pred_mode`','030a':'in A: intra chroma mode; out: MB halfword `+4`','030b':'in A: halfword `+4`; out: MB word `+8`','030c':'in A: word `+8`',
'030d':'in B: unavailable','030e':'in B: skip','030f':'in B: `mb_type`','0310':'in B: CBP','0311':'in B: chroma mode; out: edge context word','0312':'in B: halfword `+4`','0313':'in B: word `+8`; out: edge context word',
'0314':'in prev MB: unavailable','0315':'in prev MB: skip','0316':'in prev MB: `mb_type`; out: edge context','0317':'in prev MB: CBP; out: edge context','0318':'in prev MB: `mb_qp_delta`',
'0326':'FIFO in: 16 neighbour MVD/ref context words; out: edge context','0327':'FIFO in (MBAFF pair); out: edge context','032f':'MB header start (0 CABAC, 1 CAVLC); read = dequeue',
'0330':'CABAC residual: in A CBF word `+0x10`; read bit0 = ready','0331':'in A CBF word `+0x14`; read bit0 = done','0332':'in B `+0x10`; out: CBF word (`+0x10`)','0333':'in B `+0x14`; out: CBF word (`+0x14`, low 16 = luma 4x4 flags)',
'0334':'in A2 (MBAFF)','0335':'in A2 (MBAFF)','0336':'in B2 (MBAFF); out: status','0337':'in B2 (MBAFF); out: error (non-zero = error 0x12)','0338':'out (read, unused)','0339':'out (read, unused)','033f':'CABAC residual start (write 0); read = dequeue',
'033e':'CAVLC residual: bit0 = ready','0340':'CAVLC: 2-bit nA/nB class per neighbour (0 n/a, 1 normal, 2 I_PCM, 3 skip)','0341':'CAVLC: A total-coeff context (`+0x38`)','0342':'CAVLC: B total-coeff context','0343':'CAVLC: A2 (MBAFF)','0344':'CAVLC: B2 (MBAFF)','034f':'CAVLC residual start (write 0)',
'0350':'bitstream mode: 0 find start code, 1 RBSP headers, 2 CABAC, 3 CAVLC; read bit0 = ready','0360':'bit reader command: n = u(n), 0x3e = ue(v), 0x3f = se(v); read bit0 = ready','0361':'bit reader: bit0 = result ready','0362':'bit reader: value','0363':'bit reader: bits consumed (ue/se)','0364':'bit reader: error (error 0x13)',
'0370':'start-code search: bit0 = found','0371':'start-code search: NAL header byte',
'0400':'write `ctx+0x4c6 << 8 \\| ctx+0x4c4` (picture size in MBs [inferred]); read bit0 = MC/recon ready','0401':'slice: field/bottom, MBAFF, WP denominators, `chroma_qp_index_offset`, implicit flag','0402':'deblock: bits 0–1 `disable_deblocking_filter_idc`, 3–6 `slice_alpha_c0_offset_div2`, 8–11 `slice_beta_offset_div2`',
'0430':'MB: `ctx[0x4c] \\| mb_y << 8 \\| mb_x`, edge flags in bits 16+','0431':'MB word `ctx+0x4d8` (inter MB descriptor, unresolved)','0432':'MB: `coded_block_pattern`','0433':'MB: 6-bit QP fields; bits 6, 12, 18, 24 = neighbour QPs from info bits 26–31','0434':'field flags: bit 0 current MB, bits 1–4 neighbours (0 for progressive)','0436':'intra modes 0..7 / I16x16 mode','0437':'intra modes 8..15','0438':'intra chroma mode (DC → availability flags)','043f':'weighted prediction mode: 3 default/implicit, 7 explicit',
'0480':'neighbour IS_INTRA (bits 0–3), I_PCM (bits 4–7)','0481':'coded-coefficient flags: cur (0–15), left (16–19), top (24–27)','0482':'neighbour MV context from `0x0523`','04ff':'start MB reconstruction (write 1)',
'0500':'MV predictor: write `field_pic_flag`; read bit0 = ready','0501':'MV predictor: `slice_type \\| Mbaff << 4`','0502':'MV predictor per-MB flags; read bit0 = done','054f':'MV predictor command: 0 / 1 intra-or-no-motion / 2 inter','0546':'MV predictor (Sony writes 0xff or a mask)','0550':'slice: L0 reference ID table (8 writes)','0551':'slice: L1 reference ID table (8 writes)',
'0580':'intra mode predictor: left edge modes; read bit0 = ready','0581':'top edge modes; read bit0 = done','0582':'in: prev_intra_pred_mode word 0; out: modes 0..7','0583':'in: word 1; out: modes 8..15','0584':'availability flags','0585':'start (write 0)','058f':'out (read)',
}
def acc(d,r):
    if r not in d: return '—'
    s=('R' if d[r]['rd'] else '')+('W' if d[r]['wr'] else '')
    return '%s %d/%d'%(s,len(d[r]['rd']),len(d[r]['wr']))
def grp(r):
    x=int(r,16)
    if 0x442<=x<=0x47c: return 'mcq'
    if 0x503<=x<=0x545 and r not in L: return 'mvp'
    if 0x319<=x<=0x32b and r not in L: return 'hdr2'
    if 0x403<=x<=0x41a: return 'dpb'
    if x in (0x440,0x441,0x450,0x451,0x460,0x461,0x470,0x471): return 'mcq'
    return None
bank=sys.argv[3]
rows=[]; done=set()
for r in sorted(set(t2)|set(m)):
    if r[:2]!=bank: continue
    g=grp(r)
    if g and g in done: continue
    if g=='mcq': rows.append(('`0x0440..0x047c`','four quadrant groups: refs, direction, MVs, weights (see the MC/weighting doc)','','')); done.add(g); continue
    if g=='dpb': rows.append(('`0x0403..0x041a`','DPB/line buffers (Slim base+step, PSP-1000 explicit addresses)','','')); done.add(g); continue
    if g=='mvp': rows.append(('`0x0503..0x0545`','MV predictor neighbour inputs (in) / final MV, ref and direction outputs (out)','','')); done.add(g); continue
    if g=='hdr2': rows.append(('`0x0319..0x032b`','MBAFF second-pair inputs / edge context outputs','','')); done.add(g); continue
    rows.append(('`0x%s`'%r, L.get(r,'—'), acc(t2,r), acc(m,r)))
print('| Register | Meaning | Slim R/W sites | PSP-1000 R/W sites |\n| --- | --- | --- | --- |')
for a,b,c,d in rows: print('| %s | %s | %s | %s |'%(a,b,c,d))
