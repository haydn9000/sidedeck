"""Turn the two open-licence fonts into the LVGL fonts in lib/fonts/src.

  pip install pillow==12.2.0
  python tools/make_fonts.py ORBITRON.ttf RAJDHANI_SEMIBOLD.ttf

Sources (SIL Open Font License 1.1), from https://github.com/google/fonts in ofl/orbitron and ofl/rajdhani.
The results have other names, because the name "Orbitron" is reserved for the unchanged font.
"""
import pathlib
import sys

from PIL import ImageFont

OUT = pathlib.Path(__file__).parent.parent / "lib" / "fonts" / "src"
ASCII = list(range(0x20, 0x7F))
LATIN = ASCII + list(range(0xA0, 0x100)) + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026]
DIGITS = [ord(c) for c in " %-0123456789:"]


def runs(codes):
    start = prev = codes[0]
    for c in codes[1:] + [None]:
        if c != prev + 1 if c is not None else True:
            yield start, prev - start + 1
            start = c
        prev = c


def make(name, ttf, px, codes, line, base, licence, weight=None, fallback=None):
    font = ImageFont.truetype(ttf, px, layout_engine=ImageFont.Layout.BASIC)
    if weight:
        font.set_variation_by_axes([weight])
    missing = font.getmask("\uFFFF").getbbox(), bytes(font.getmask("\uFFFF"))
    codes = [c for c in codes if c in (0x20, 0xA0) or (font.getmask(chr(c)).getbbox(), bytes(font.getmask(chr(c)))) != missing]
    data, glyphs = bytearray(), ["    {0, 0, 0, 0, 0, 0},"]
    for c in codes:
        mask, (ox, oy) = font.getmask2(chr(c), "L", anchor="ls")
        w, h = mask.size
        if not mask.getbbox():
            w = h = 0
        at = len(data)
        nibbles = [(v + 8) // 17 for v in bytes(mask)[:w * h]]
        nibbles += [0] * (len(nibbles) % 2)
        data += bytes(a << 4 | b for a, b in zip(nibbles[::2], nibbles[1::2]))
        adv = round(font.getlength(chr(c)) * 16)
        glyphs.append(f"    {{{at}, {adv}, {w}, {h}, {ox if w else 0}, {-(oy + h) if h else 0}}},")
    maps, gid = [], 1
    for start, n in runs(codes):
        maps.append(f"    {{{start}, {n}, {gid}, NULL, NULL, 0, LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},")
        gid += n
    rows = [", ".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    text = "\n".join([
        f"// Made by tools/make_fonts.py. {licence} SIL Open Font License 1.1.",
        '#include "fonts.h"', "",
        "static const uint8_t bitmap[] = {", *rows, "};", "",
        "static const lv_font_fmt_txt_glyph_dsc_t glyphs[] = {", *glyphs, "};", "",
        "static const lv_font_fmt_txt_cmap_t cmaps[] = {", *maps, "};", "",
        "static lv_font_fmt_txt_glyph_cache_t cache;",
        "static const lv_font_fmt_txt_dsc_t dsc = {.glyph_bitmap = bitmap, .glyph_dsc = glyphs, .cmaps = cmaps, "
        f".cmap_num = {len(maps)}, .bpp = 4, .cache = &cache}};", "",
        f"const lv_font_t {name} = {{.get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,",
        f"    .line_height = {line}, .base_line = {base}, .dsc = &dsc" + (f", .fallback = &{fallback}" if fallback else "") + "};", ""])
    (OUT / f"{name}.c").write_text(text, encoding="ascii", newline="\n")
    print(name, len(codes), "glyphs", len(data), "bytes")


def main():
    orbitron, rajdhani = sys.argv[1:3]
    # Same line boxes as LVGL's Montserrat, which fills in the icons
    for size, line, base in ((16, 18, 3), (18, 21, 4), (20, 22, 4), (24, 27, 5), (28, 30, 5)):
        make(f"neon_text_{size}", rajdhani, round(size * 1.15), LATIN, line, base,
             "From Rajdhani SemiBold, (c) 2014 Indian Type Foundry.", fallback=f"neon_sign_{size}")
    # Named after the height of a capital, which is also the whole line box
    for cap, codes in ((10, ASCII), (14, ASCII), (22, ASCII), (44, DIGITS)):
        make(f"neon_head_{cap}", orbitron, round(cap / .72), codes, cap, 0,
             "(c) 2018 The Orbitron Project Authors, changed and renamed.", weight=800)


if __name__ == "__main__":
    main()
