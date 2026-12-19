# ME firmware static-analysis helpers

Host-side scripts used for [docs/me-firmware-661-avc-analysis.md](../../docs/me-firmware-661-avc-analysis.md), [docs/me-avc-asic-banks.md](../../docs/me-avc-asic-banks.md) and [docs/psp-usb-accessories-661.md](../../docs/psp-usb-accessories-661.md).
They contain no Sony code or data; they read files you extract yourself from the
official PSP 6.61 updater. Never commit the extracted firmware or listings of it.

Requirements: Python 3.11+ and `pip install capstone` (tested with 5.0.7).

## Extract

Build pspdecrypt at the revision `tools/ppsspp/prepare-me-firmware.py` pins, then
decrypt everything (no `-e`) into a directory outside the repository:

```sh
pspdecrypt -A -O /path/outside/repo/661 661.PBP   # updater SHA-256 dc23a6da…f552
```

`F0/kd/resource/{meimg,me_t2img,me_sdimg,me_blimg}.img` are then plain MIPS
code that loads at `0x88300000`; the `.img.2` files are their second (data) part.
Kernel PRXs such as `F0/kd/me_wrapper.prx` are decrypted ELF files.

## Scripts

| Script | Use |
| --- | --- |
| `medis.py IMG BASE START END` | Disassemble a range. Decodes the ME AVC instructions (`avc_rd`/`avc_wr`: op `0x1a`/`0x2c` with `rs = 7`) and Allegrex `max`/`min`. |
| `avcscan.py IMG 88300000 [OUT.json]` | Count AVC register reads and writes per bank; with `OUT.json`, write every access site and a per-function register list. |
| `prxstubs.py PRX [--dump-segment F]` | List a PRX's exports and import stubs (NIDs) and optionally save its segment so `medis.py F 0 …` can disassemble it. |
| `bootcallers.py KD_DIR NID` | Find calls to an imported NID in every PRX of a directory, with the argument setup, e.g. `5dff5c50` (`sceMeBootStart`). |
| `prxdis.py PRX info\|dis S E\|str\|data A N\|hex A N\|usbdesc` | Load a decrypted PRX at base 0 with its relocations (both `0x700000A0` and the compressed `0x700000A1` format), list exports/imports by name, disassemble with string and stub annotations, and print USB descriptor templates. Names come from `$PRXDIS_NIDS` (see `nidb.py`). |
| `prx2bin.py PRX OUT_PREFIX` | Apply every relocation of a decrypted PRX (segment 0 at 0, later segments at their `p_vaddr`) and write `OUT_PREFIX.bin`, a flat image for a disassembler or a Ghidra BinaryLoader import, plus `OUT_PREFIX.syms` (export and import-stub names). Do not commit the output. |
| `nidb.py OUT.json ROOT...` | Build the NID-to-name JSON for `prxdis.py` from psplibdoc XML files, for example a clone of `mathieulh/PSP-PRX-Libraries-Documentation-Project` (its 5.00 zip and `xml/` folders). Do not commit the result. |
| `regtable.py T2.json MEIMG.json BANK` | Print the bank's register inventory table of `docs/me-avc-asic-banks.md` from two `avcscan.py` JSON files (`BANK` = `00`..`05`). |

Example: compare the PSP-1000 and Slim AVC drivers.

```sh
python3 -I avcscan.py $FW/F0/kd/resource/meimg.img    88300000 /tmp/meimg.json
python3 -I avcscan.py $FW/F0/kd/resource/me_t2img.img 88300000 /tmp/t2.json
python3 -I medis.py   $FW/F0/kd/resource/meimg.img    88300000 8833a4e8 8833a600
```
