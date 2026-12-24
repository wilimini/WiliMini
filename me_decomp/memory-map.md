# ME address spaces and symbol recovery

Scope: PSP 6.61 Slim-generation `me_t2img.img`, as reconstructed in
[`bc1d159`](https://github.com/wilimini/WiliMini/commit/bc1d15944af119cd95ab22eb0dd03e17fe5c2a28).
This is a static cross-reference, not a verified replacement firmware or a linker
script. No proprietary firmware bytes are included.

The address is only meaningful together with its **address space, access type
and initialization phase**. In particular, ME-local RAM is not the main CPU's
RAM at the same numeric address. An AVC register ID and a VME DMA scratchpad
word offset are not CPU addresses.

## Physical-first address spaces

The physical address is the canonical key **within the ME's address space**.
The CPU-visible address is retained to choose the correct cache/privilege
attributes. The [Reload memory map][reload] explicitly lists the VME physical-region bases
and uses the bit-30-set aliases for register access. PSP's KU1 uncached alias
is documented in [PSPTEK][psptek] and [PPSSPP's hardware measurements][cache].
Consequently the VME physical column is KU1-derived within the ME domain,
not an independently measured bus or SC-backing address.

| Physical address / range (ME domain) | Region | Documented ME-visible access address | Evidence / qualifications |
| --- | --- | --- | --- |
| `0x00000000..0x003fffff` | ME-local eDRAM on PSP-2000+ | `0x00000000..` / normal KSEG aliases | [Reload memory map][reload]; PSP-1000 has 2 MiB instead. |
| `0x00180000` | ME heap start | `0x00180000` | [me_heap.c](src/05_vme_heap_rt/me_heap.c); distinct from a physical memory size. |
| `0x00340000..0x003fffff` | Local payload destination and subsequent local tables/globals | `0x00340000..` | [me_boot_loop.c](src/01_kernel_boot/me_boot_loop.c); individual extents still need recovery. |
| `0x08000000..` | Shared main RAM | Normal cached/uncached aliases | Valid RAM size and partitions depend on model. |
| `0x08300000` | ME firmware code base in shared kernel RAM | `0x88300000` / `0xa8300000` | [Custom Core README][core]; [analysis notes](../docs/me-firmware-661-avc-analysis.md). |
| `0x08300000..0x0838e193` | Candidate flat decrypted image window | `0x88300000..0x8838e193` | Based on the stated image length; verify the exact input to `diff_fn.py`. |
| `0x0838e194..0x083ffbff` | Window zeroed at cold boot in reconstructed code | `0x8838e194..0x883ffbff` | Do not assume a table at a pointer in this span is present in the raw file. |
| `0x04000000..0x04007fff` (KU1-derived) | Four canonical VME Base buffers | `0x44000000..0x44007fff` | [VME header][header], [VME emulator memory][memory]; each buffer is 2048 words (0x2000 bytes). |
| `0x04020000..0x04027fff` (KU1-derived) | Four canonical VME Top buffers | `0x44020000..0x44027fff` | Same indexing; other mirrors not normalized. |
| `0x040f8000..0x040f81a7` (KU1-derived) | VME datapath configuration | `0x440f8000..0x440f81a7` | [VME emulator registers][regs]; 106 32-bit registers in current emulator model. |
| `0x040ff000..` (KU1-derived) | VME DMA control | `0x440ff000..` | [VME header][header], [Reload memory map][reload]; fields depend on command. |
| `0x1c000000..` (segment-derived) | SoC control MMIO | `0xbc000000..` | [Hardware register header][hw]; hardware decode/individual registers not all independently verified. |
| `0x1fc00600..0x1fc007ff` (segment-derived) | ME boot and SC/ME command mailbox | `0xbfc00600..0xbfc007ff` | [me_boot_loop.c](src/01_kernel_boot/me_boot_loop.c); retain actual hardware access addresses. |

### Segment bits are not relocation

For the normal MIPS direct-mapped aliases in use here, the segment
conversion is `addr & 0x1fffffff`. The VME DMA helper in
[vme_hw.c](src/05_vme_heap_rt/vme_hw.c) instead constructs
`(addr & 0x1fffffff) | 0x40000000`, matching Custom Core's `useg_mem`.
This is not an instruction for rewriting every literal.

| Source address | Segment-stripped candidate | DMA helper result |
| --- | --- | --- |
| `0x003c9a04` | `0x003c9a04` (local eDRAM) | `0x403c9a04` |
| `0x883c9a04` | `0x083c9a04` (main RAM) | `0x483c9a04` |
| `0x88300000` | `0x08300000` | `0x48300000` |
| `0x44001ffc` | `0x04001ffc` (KU1-derived ME aperture) | Not a recommendation to DMA to this address |

The first two addresses are **not equivalent** under segment conversion. The documented `0x440xxxxx` aperture is a PSP KU1 uncached alias, not KSEG0/KSEG1. The matching ME physical region is obtained by clearing bit 30; the numerical overlap with SC VRAM does not establish shared physical backing.
Recover the cold-boot copy/decompression mapping before deciding whether
a firmware data reference is a relocation, a second copy, or a reconstruction
error.

The AVC module has another address encoding altogether: the
[AVC address helpers](src/12_avc/avc_regs.c) pack/unpack address units and bank
selection; `0x0111` programs the DMA window and `0x0112` selects bank geometry.
These are register IDs, not MMIO addresses or byte offsets.

## Cross-reference index

[`names/address-references.tsv`](names/address-references.tsv) records
**737 distinct literal/annotated addresses, 3135 source sites**, scanned across
90 C files and 3 headers in the pinned reconstruction, including existing data
symbols from the naming overlay. It preserves source locations at the exact
base commit and proposes names only from explicit source clues or documented
upstream register indices. 452 entries have at least one name or index;
these include 61 neutral `vme_ucode_at_...` names derived solely from direct
`vme_load_microcode` calls, not decoded algorithms.

The index is a conservative first pass: direct typed pointer casts, MMIO
address macros, VME register macros with literal arguments, selected VME DMA
function arguments and address-annotated extern globals. It is not exhaustive:
computed addresses, GP-relative globals without explicit addresses, indirect
calls, arrays, and assembly operands require further cross-referencing.
The `physical_address` column lists documented local/shared RAM locations or
segment-derived MMIO candidates, qualified by `physical_status`. VME rows use the KU1-derived physical address and retain the documented
ME-visible `address`. `segment_derived` and `ku1_derived` describe numerical
alias conversions supported by the architecture and upstream mapping, not
independently measured bus decoding or shared backing.
No byte data is extracted from Sony binaries.

Confidence:
- `upstream`: an upstream implementation documents the region/register or
  buffer index; no additional real-hardware verification was done here.
- `index_only`: the register number is known but its semantic name is not.
- `region_only`: region is classified; the object's contents/type remain open.
- `review_address`: reference falls in the reconstructed boot-zeroed window.
- `review_expression`: arithmetic anchor, not necessarily an accessed location.
- `not_mapped`: pointer sentinel/arithmetic rather than a mapped address.

### Concrete recoveries

- `0x44001ffc` = Base buffer 0, byte offset 0x1ffc, word index 2047.
- `0x44003ffc` = Base buffer 1, last word.
- `0x440f806c` = datapath register 27, SWEN (FU selection), used in
  [AAC SBR](src/03_aac/aac_sbr_bs_qmf.c).
- `0x440f8070` = datapath register 28, Top routing.
- `0x440f8084` = datapath register 33, PE0 Top AGU mode; register 34
  (`0x440f8088`) is its count.
- `0x440ff010` is the DMA memory-address register; `0x440ff018` is the
  DMA scratchpad word offset, not a CPU pointer.
- `0x003ce870` is annotated as the ME command dispatch table;
  `0x003d0240` as the I-cache hook. The former has 400 entries in
  the reconstructed main loop.
- `0x003c9a04` is explicitly passed as a VME microprogram pointer in
  [JPEG CSC](src/04_jpeg_csc/jpeg_csc_vme.c). Keep the original address and use
  the neutral symbol `vme_ucode_at_003c9a04` until its contents are decoded.
- [JPEG template loader](src/02_jpeg/jpeg_api.c) copies 0x69 words (420 bytes)
  from each of several local addresses, spaced by 0x1a4 bytes. This gives
  concrete bounds for extracting *those* templates from a local decompressed
  payload supplied by the user, not a universal VME program size.

## Important discrepancy to resolve before changing C

The reconstructed [ATRAC3plus VME synthesis](src/08_atrac3plus/atrac3p_vme_synth.c)
loads templates at `0x883a6cdc`, `0x883a7024`, etc., which fall inside the
window zeroed in `me_boot`. Their low 24-bit counterparts
`0x003a6cdc`, `0x003a7024` lie inside the local KL4E output range and
are spaced by 0x1a4 bytes like the JPEG templates. That is a concrete
relocation/address-recovery hypothesis, **not proof**: the main-RAM objects
could also be populated later or the boot reconstruction could be wrong.
The index flags 132 distinct addresses in the zeroed window for review.
Do not globally replace `0x883xxxxx` with `0x003xxxxx`.

Also, named externs are annotations, not resolved definitions. For example the
same address `0x00340000` has both `g_sas_default_const` and
`g_wma_const_340000` in different sources; preserve both candidate names
until the object identity, width and lifetime are checked. A name collision
does not by itself prove an error.

## Verification sequence

1. Given a legally obtained decrypted image, identify raw spans and the
   second KL4E payload; record hashes, file offsets, load ranges and exact
   decompressed length separately. A flat `addr - 0x88300000` is only valid
   for the verified flat region.
2. Compare original instruction sequences around the suspicious microcode
   references, including `lui`/low immediate, `$gp`-relative loads, and DMA
   helper calls. Check initialization writes and use actual pointers, not
   a disassembler's synthetic labels.
3. With a captured ME memory snapshot after stock initialization, compare
   local and shared-RAM candidate regions. Match known template blocks and
   function-pointer table entries; avoid reading arbitrary MMIO as RAM.
4. Promote confirmed names to the central memory map and linker/data
   definitions; replace a few direct literal uses with named constants
   first, then compile and check instruction diffs. Only change numerical
   address values with independent evidence.
5. Decode verified VME microprogram blocks with the upstream VME bitstream
   format and compare configuration writes to the VME emulator; this is a
   separate step from MIPS reassembly/functional verification.

This first pass changes no executable code, no addresses, and no default build
or release path. The original decompilation remains unchanged.

[core]: https://github.com/mcidclan/psp-media-engine-custom-core/blob/0668e9770146d66f914c38647758ed8d32f70838/README.md
[header]: https://github.com/mcidclan/psp-media-engine-custom-core/blob/0668e9770146d66f914c38647758ed8d32f70838/vme-lib.h
[hw]: https://github.com/mcidclan/psp-media-engine-custom-core/blob/0668e9770146d66f914c38647758ed8d32f70838/hw-registers.h
[reload]: https://github.com/mcidclan/psp-media-engine-reload/blob/006ac291d03ce0fb35b2df1567ad55b838e1da17/README.md#memory-map
[memory]: https://github.com/Th6uD1nk/vme2-next-level/blob/f9178abcf9096923ba0361f5f86a5a082928b438/vmee/memory.py
[regs]: https://github.com/Th6uD1nk/vme2-next-level/blob/f9178abcf9096923ba0361f5f86a5a082928b438/vmee/registers.py

[psptek]: https://uofw.github.io/upspd/docs/hardware/PSPTEK.htm
[cache]: https://www.ppsspp.org/docs/psp-hardware/cpu/caches/
