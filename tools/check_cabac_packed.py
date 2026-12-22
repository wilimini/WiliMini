"""Check a one-word H.264 CABAC decision table against FFmpeg 6.1.2."""

import argparse
import difflib
from pathlib import Path
import re


def read_tables(source):
    text = (source / "libavcodec/cabac.c").read_text()
    body = text.split("ff_h264_cabac_tables)", 1)[1].split("{", 1)[1].split("}", 1)[0]
    body = re.sub(r"//[^\n]*", "", body)
    # FFmpeg writes some uint8_t initializers as negative decimal values.
    data = bytes(int(v) & 255 for v in body.split(",") if v.strip())
    if len(data) != 512 + 512 + 256 + 63:
        raise ValueError("Unexpected FFmpeg CABAC table layout")
    return data[512:1024], data[1024:1280]


def check(lps, transitions):
    # Low byte can go straight to sb on the MPS path.
    words = [(width << 24) | (transitions[127 - (i & 127)] << 8)
             | transitions[128 + (i & 127)] for i, width in enumerate(lps)]
    count = 0
    for span in range(256, 512):
        for state in range(128):
            width = lps[2 * (span & 0xC0) + state]
            split = (span - width) << 17
            # Model the Allegrex ins offset and signed lw displacement.
            offset = ((span << 3) & ~(127 << 2)) | (state << 2)
            offset -= 2048
            if offset != 4 * (((span >> 6) & 3) * 128 + state):
                raise ValueError((span, state, offset))
            word = words[offset // 4]
            size = word >> 24
            threshold = (span - size) << 17
            for low in (1, split - 1, split, split + 1, (span << 17) - 1):
                mask = (split - low) >> 31
                index = state ^ mask
                ref = (index & 1, transitions[128 + index],
                       width if mask else span - width, low - (split & mask))
                take = int(low > threshold)
                got = ((state & 1) ^ take, (word >> (8 * take)) & 255,
                       size if take else span - size, low - threshold * take)
                if got != ref:
                    raise ValueError((span, state, low, ref, got))
                count += 1
    print(f"{len(words)} words, {len(words) * 4} bytes, {count} decisions matched")

    return words


def experimental_patch(source, words):
    """Generate a diff for an isolated, already PSP-patched FFmpeg tree."""
    name = "libavcodec/cabac_functions.h"
    original = (source / name).read_text()
    rows = [", ".join(f"0x{w:08x}" for w in words[i:i + 8])
            for i in range(0, len(words), 8)]
    table = "static const uint32_t psp_packed[512] = {\n"
    table += "".join(f"    {row},\n" for row in rows) + "};\n"
    if "psp_packed[" in original:
        raise ValueError("Already patched")
    updated = original
    for old, new in [
        ("/* The probability state", table + "/* The probability state"),
        ("    int RangeLPS= ff_h264_lps_range[2*(c->range&0xC0) + s];",
         """#if defined(__PSP__) && PSP_CABAC_MOVN
    unsigned packed = psp_packed[2*(c->range&0xC0) + s];
    int RangeLPS = packed >> 24;
#else
    int RangeLPS= ff_h264_lps_range[2*(c->range&0xC0) + s];
#endif"""),
        ("int RangeLPS = lps_tab[2 * (range & 0xC0) + s];",
         """unsigned packed = psp_packed[2 * (range & 0xC0) + s];
    int RangeLPS = packed >> 24;"""),
        ("*state= (ff_h264_mlps_state+128)[s];", "*state = packed;"),
        ("*state = mlps_tab[s];", "*state = packed;"),
    ]:
        if old not in updated:
            raise ValueError(f"Unexpected PSP CABAC code near {old}")
        updated = updated.replace(old, new, 1)
    # A 0/1 predicate drives movn and flips only the returned bin.
    # Reuse alternate after its last use to avoid another live register.
    for old, new in [
        (r'"subu  %[mask], %[split], %[low]\n\t"' + "\n" +
         r'        "sra   %[mask], %[mask], 31\n\t"',
         r'"sltu  %[mask], %[split], %[low]\n\t"'),
        (r'"xor   %[state], %[state], %[mask]\n\t"',
         r'''"srl   %[alternate], %[packed], 8\n\t"
        "xor   %[state], %[state], %[mask]\n\t"
        "movn  %[packed], %[alternate], %[mask]\n\t"'''),
        ('[state] "+r" (s)', '[state] "+&r" (s), [packed] "+&r" (packed)'),
    ]:
        if updated.count(old) != 2:
            raise ValueError(f"Unexpected Allegrex assembly near {old}")
        updated = updated.replace(old, new)
    return "".join(difflib.unified_diff(original.splitlines(True), updated.splitlines(True),
                                        "a/" + name, "b/" + name))


def scan_patch(source):
    """Add the EABI scans to a tree with the packed table already applied."""
    base = source / "libavcodec"
    header = (base / "cabac_functions.h").read_text()
    makefile = (base / "Makefile").read_text()
    objects = "+= h264dec.o h264_cabac.o"
    if ("psp_packed[512]" not in header or "ff_psp_sig_scan" in header
            or makefile.count(objects) != 1 or (base / "cabac-scan.S").exists()):
        raise ValueError("Expected packed FFmpeg H.264 sources without scan assembly")

    wrapper = ''''''"""#if UNCHECKED_BITSTREAM_READER && CABAC_BITS == 16 && defined(__mips_eabi)
_Static_assert(__builtin_offsetof(CABACContext, low) == 0 &&
               __builtin_offsetof(CABACContext, range) == 4 &&
               __builtin_offsetof(CABACContext, bytestream) == 12, "CABAC scan ABI");
int ff_psp_sig_scan(CABACContext *, int, uint8_t *, int *, intptr_t, const uint32_t *);
int ff_psp_sig_scan8(CABACContext *, uint8_t *, uint8_t *, int *,
                     const uint8_t *, const uint32_t *, const uint8_t *);

static av_always_inline int decode_significance_psp(CABACContext *c, int max_coeff,
    uint8_t *base, int *index, intptr_t delta)
{
    if (max_coeff == 1) {
        *index = 0;
        return 1;
    }
    return ff_psp_sig_scan(c, max_coeff - 2, base, index, delta, psp_packed);
}

static av_always_inline int decode_significance_8x8_psp(CABACContext *c, uint8_t *base,
    int *index, uint8_t *last, const uint8_t *offsets)
{
    return ff_psp_sig_scan8(c, last, base, index, offsets, psp_packed,
                            ff_h264_last_coeff_flag_offset_8x8);
}
#else
"""
    start = header.rindex("static ", 0, header.index("int decode_significance_psp("))
    end = header.index("\n#endif", header.index("int decode_significance_8x8_psp("))
    updated = header[:start] + wrapper + header[start:end] + "\n#endif" + header[end:]
    assembly = Path(__file__).with_name("cabac-scan.S").read_text()
    changes = [
        ("cabac_functions.h", header, updated),
        ("Makefile", makefile, makefile.replace(objects, "+= cabac-scan.o h264dec.o h264_cabac.o")),
        ("cabac-scan.S", "", assembly),
    ]
    return "".join(line for name, old, new in changes
                   for line in difflib.unified_diff(old.splitlines(True), new.splitlines(True),
                                                    "a/libavcodec/" + name if old else "/dev/null",
                                                    "b/libavcodec/" + name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, nargs="?", default=Path("build/ffmpeg-source"))
    output_group = parser.add_mutually_exclusive_group()
    output_group.add_argument("--scan-patch", type=Path, help="Create scan diff after packing")
    output_group.add_argument("--patch", type=Path, help="Write an experimental diff to a new file")
    args = parser.parse_args()
    words = check(*read_tables(args.source))
    destination = args.patch or args.scan_patch
    if destination:
        patch = scan_patch(args.source) if args.scan_patch else experimental_patch(args.source, words)
        with destination.open("x") as output:
            output.write(patch)
