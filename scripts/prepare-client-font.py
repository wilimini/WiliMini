#!/usr/bin/env python3
"""Rasterize WenQuanYi at native PSP sizes; optionally merge Noto fallback glyphs
(monochrome Emoji, Dingbats, Greek/Cyrillic, extra symbols) into wqy.bmf."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

try:
    from fontTools.ttLib import TTFont
except ImportError:
    TTFont = None

BASE_CODEPOINTS = sorted(
    set(range(32, 127))
    | set(range(160, 0x300))
    | set(range(0x2000, 0x2070))
    | set(range(0x2190, 0x2700))
    | set(range(0x3000, 0x3100))
    | set(range(0x3400, 0xA000))
    | set(range(0xFF00, 0xFFF0))
)

EXTRA_CODEPOINTS = sorted(
    (
        set(range(0x0370, 0x0500))      # Greek & Cyrillic (kaomoji, foreign titles)
        | set(range(0x2070, 0x2190))    # Superscripts, subscripts, currency, letterlike
        | set(range(0x2700, 0x2800))    # Dingbats (sparkles, hearts, stars, checkmarks)
        | set(range(0x2B00, 0x2C00))    # Misc symbols & arrows
        | set(range(0x31F0, 0x3300))    # Enclosed CJK / circled numbers
        | set(range(0x1F000, 0x1F030))  # Mahjong tiles
        | set(range(0x1F100, 0x1F260))  # Enclosed alphanumeric / ideographic supplement
        | set(range(0x1F300, 0x1F700))  # Misc Symbols & Pictographs, Emoticons, Transport
        | set(range(0x1F900, 0x1FB00))  # Supplemental Symbols & Pictographs, Extended-A
    ) - set(range(0x1F3FB, 0x1F400))    # Skip Fitzpatrick skin-tone modifier swatches
)


def font_cmap(path: Path):
    if TTFont is not None:
        with TTFont(path, lazy=True) as tf:
            return set(tf.getBestCmap().keys())
    return None


def load_existing_bmf(path: Path):
    data = path.read_bytes()
    if data[:8] != b'BMFONT01':
        raise ValueError(f'Not a BMFONT01 file: {path}')
    count = struct.unpack_from('<I', data, 8)[0]
    data_offset = 12 + count * 12
    glyphs = {}
    for i in range(count):
        cp, size, adv, w, h, off = struct.unpack_from('<IBBBBI', data, 12 + i * 12)
        nbytes = (w * h + 1) // 2
        packed = data[data_offset + off:data_offset + off + nbytes]
        glyphs[(size, cp)] = (adv, w, h, packed)
    return glyphs


def rasterize_glyph(font, cp: int, size: int, fit_box: bool):
    width, height = size + 2, size + 4
    ch = chr(cp)
    im = Image.new('L', (width, height))
    draw = ImageDraw.Draw(im)
    if fit_box:
        # Use consistent default anchor ('la') for both getbbox and draw.text, and
        # align vertically to WenQuanYi CJK visual box [1 .. size + 2] (center = (size + 3) / 2).
        bbox = font.getbbox(ch)
        if not bbox or bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            return None
        bw, bh = bbox[2] - bbox[0], bbox[3] - bbox[1]
        max_w, max_h = size, size
        if bw > max_w or bh > max_h:
            scale = min(max_w / bw, max_h / bh)
            tmp = Image.new('L', (bw + 4, bh + 4))
            ImageDraw.Draw(tmp).text((2 - bbox[0], 2 - bbox[1]), ch, font=font, fill=255)
            cropped = tmp.crop((2, 2, 2 + bw, 2 + bh))
            nw = max(1, min(max_w, round(bw * scale)))
            nh = max(1, min(max_h, round(bh * scale)))
            resized = cropped.resize((nw, nh), Image.Resampling.LANCZOS)
            px = (width - nw) // 2
            py = max(0, min(height - nh, (size + 2 - nh) // 2))
            im.paste(resized, (px, py))
            adv = min(width, max(size, nw + 2))
        else:
            ox = (width - bw) // 2 - bbox[0]
            oy = max(0, min(height - bh, (size + 2 - bh) // 2)) - bbox[1]
            draw.text((ox, oy), ch, font=font, fill=255)
            adv = min(width, max(round(font.getlength(ch)), bw + 2))
    else:
        draw.text((0, size), ch, font=font, fill=255, anchor='ls')
        adv = max(1, min(width, round(font.getlength(ch))))
    raw = im.tobytes()
    if not any(raw):
        return None
    alpha = [(v + 8) // 17 for v in raw]
    packed = bytes(
        alpha[i] | ((alpha[i + 1] if i + 1 < len(alpha) else 0) << 4)
        for i in range(0, len(alpha), 2)
    )
    return (adv, width, height, packed)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('font', type=Path, nargs='?', help='Primary WenQuanYi TTF/TTC font')
    p.add_argument('--merge', type=Path, help='Existing wqy.bmf to preserve and extend')
    p.add_argument('--fallback', type=Path, action='append', default=[],
                   help='Fallback TTF/OTF fonts (e.g. NotoEmoji, NotoSansSymbols2, NotoSans)')
    a = p.parse_args()
    if not a.font and not a.merge:
        p.error('Provide either a primary font path or --merge <wqy.bmf>')

    root = Path(__file__).resolve().parents[1]
    out = root / 'client/assets/font'
    out.mkdir(parents=True, exist_ok=True)

    glyphs = {}
    manifest_prev = {}
    if a.merge:
        glyphs = load_existing_bmf(a.merge)
        mp = out / 'MANIFEST.json'
        if mp.exists():
            manifest_prev = json.loads(mp.read_text(encoding='utf-8'))
    else:
        for size in (12, 14, 16):
            font = ImageFont.truetype(str(a.font), size, layout_engine=ImageFont.Layout.BASIC)
            width, height = size + 2, size + 4
            for cp in BASE_CODEPOINTS:
                im = Image.new('L', (width, height))
                ImageDraw.Draw(im).text((0, size), chr(cp), font=font, fill=255, anchor='ls')
                alpha = [(v + 8) // 17 for v in im.tobytes()]
                packed = bytes(
                    alpha[i] | ((alpha[i + 1] if i + 1 < len(alpha) else 0) << 4)
                    for i in range(0, len(alpha), 2)
                )
                glyphs[(size, cp)] = (round(font.getlength(chr(cp))), width, height, packed)

    # Fill extra codepoints (Emoji, Dingbats, Greek/Cyrillic, symbols) from fallback fonts.
    fallback_meta = []
    if a.fallback:
        cmaps = [font_cmap(fp) for fp in a.fallback]
        added_total = 0
        for fb_idx, fp in enumerate(a.fallback):
            cmap = cmaps[fb_idx]
            is_emoji = 'emoji' in fp.name.lower() or 'symbol' in fp.name.lower()
            fb_added = 0
            for size in (12, 14, 16):
                font = ImageFont.truetype(str(fp), size, layout_engine=ImageFont.Layout.BASIC)
                for cp in EXTRA_CODEPOINTS:
                    if (size, cp) in glyphs:
                        continue
                    if cmap is not None and cp not in cmap:
                        continue
                    res = rasterize_glyph(font, cp, size, fit_box=is_emoji)
                    if res is not None:
                        glyphs[(size, cp)] = res
                        fb_added += 1
            added_total += fb_added
            fallback_meta.append({
                'source': fp.name,
                'source_sha256': hashlib.sha256(fp.read_bytes()).hexdigest(),
                'glyphs_added': fb_added,
            })
        print(f'Added {added_total} fallback glyph records across 3 sizes')

    records, pixels, shared = [], bytearray(), {}
    for (size, cp) in sorted(glyphs.keys()):
        adv, w, h, packed = glyphs[(size, cp)]
        offset = shared.get(packed)
        if offset is None:
            offset = len(pixels)
            shared[packed] = offset
            pixels.extend(packed)
        records.append((cp, size, adv, w, h, offset))

    bmf_path = out / 'wqy.bmf'
    with bmf_path.open('wb') as f:
        f.write(b'BMFONT01' + struct.pack('<I', len(records)))
        for rec in records:
            f.write(struct.pack('<IBBBBI', *rec))
        f.write(pixels)

    manifest = {
        'family': 'WenQuanYi Micro Hei + Google Noto fallback',
        'source': a.font.name if a.font else manifest_prev.get('source', 'wqy-microhei-0.2.0-beta.ttc'),
        'source_sha256': hashlib.sha256(a.font.read_bytes()).hexdigest()
        if a.font else manifest_prev.get('source_sha256', ''),
        'fallbacks': fallback_meta,
        'sizes': [12, 14, 16],
        'glyphs': len(records),
        'coverage': 'Latin, Greek, Cyrillic, symbols, punctuation, kana, BMP CJK, fullwidth, Dingbats and monochrome Emoji',
        'format': '4-bit coverage; sorted index; glyphs loaded through a bounded cache',
        'bytes': bmf_path.stat().st_size,
    }
    (out / 'MANIFEST.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')

    if a.font:
        icons = []
        for i in range(3, 8):
            im = Image.open(root / f'client/assets/wiliwili/{i:02}.png').convert('RGBA')
            icons.append([((alpha // 17) << 12) | ((r // 17) << 8) | ((g // 17) << 4) | (b // 17)
                          for r, g, b, alpha in im.getdata()])
        with (root / 'client/assets/wiliwili/sidebar.hpp').open('w', encoding='utf-8') as f:
            f.write('// Generated from the licensed Wiliwili sidebar PNG assets.\n#pragma once\n')
            f.write('static const unsigned short sidebarPixels[5][484] = {\n')
            for icon in icons:
                f.write('{' + ','.join(map(str, icon)) + '},\n')
            f.write('};\n')
    print(bmf_path, bmf_path.stat().st_size, 'records:', len(records))


if __name__ == '__main__':
    main()
