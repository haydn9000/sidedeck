"""Copy the few symbols we use (plus, backspace, play...) out of LVGL's fonts into lib/fonts/src.

  python tools/make_symbols.py .pio/libdeps/es3c35p/lvgl

LVGL's own fonts would take 130 KB for them. It finds the LV_SYMBOL_ names in src, so run it again after using a new one.
The symbols are from Font Awesome 5 Free, whose font is under the SIL Open Font License 1.1.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).parent.parent
LVGL = pathlib.Path(sys.argv[1]) / "src" / "font"


def array(text, name):
    return re.search(name + r"\[\] = \{(.*?)\n\};", text, re.S)[1]


names = sorted({n for f in (ROOT / "src").glob("*.*") for n in re.findall(r"LV_SYMBOL_[A-Z_]+", f.read_text("utf-8"))})
known = dict(re.findall(r'#define (LV_SYMBOL_\w+)\s+"((?:\\x\w\w)+)"', (LVGL / "lv_symbol_def.h").read_text("utf-8")))
codes = sorted({ord(bytes.fromhex(known[n].replace("\\x", "")).decode()) for n in names})

for size in (16, 18, 20, 24, 28):
    text = (LVGL / f"lv_font_montserrat_{size}.c").read_text("utf-8")
    assert ".bpp = 4" in text and ".bitmap_format = 0" in text
    order = [int(c, 16) for c in re.findall(r"/\* U\+(\w+)", array(text, "glyph_bitmap"))]
    places = [[int(v) for v in re.findall(r"= (-?\d+)", g)] for g in re.findall(r"\{(\.bitmap_index.*?)\}", array(text, "glyph_dsc"))][1:]
    assert len(order) == len(places)
    dots = [int(v, 16) for v in re.findall(r"\b0x[0-9a-f]+", re.sub(r"/\*.*?\*/", "", array(text, "glyph_bitmap")))]
    data, glyphs, maps = [], ["    {0, 0, 0, 0, 0, 0},"], []
    for i, code in enumerate(codes):
        at, adv, w, h, x, y = places[order.index(code)]
        glyphs.append(f"    {{{len(data)}, {adv}, {w}, {h}, {x}, {y}}},")
        data += dots[at:at + (w * h + 1) // 2]
        maps.append(f"    {{{code}, 1, {i + 1}, NULL, NULL, 0, LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},")
    line, base = (re.search(rf"\.{k} = (\d+)", text)[1] for k in ("line_height", "base_line"))
    (ROOT / "lib" / "fonts" / "src" / f"neon_sign_{size}.c").write_text("\n".join([
        "// Made by tools/make_symbols.py. From Font Awesome 5 Free, (c) Fonticons, Inc. SIL Open Font License 1.1.",
        '#include "fonts.h"', "",
        "static const uint8_t bitmap[] = {", *(", ".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)), "};", "",
        "static const lv_font_fmt_txt_glyph_dsc_t glyphs[] = {", *glyphs, "};", "",
        "static const lv_font_fmt_txt_cmap_t cmaps[] = {", *maps, "};", "",
        "static lv_font_fmt_txt_glyph_cache_t cache;",
        f"static const lv_font_fmt_txt_dsc_t dsc = {{.glyph_bitmap = bitmap, .glyph_dsc = glyphs, .cmaps = cmaps, .cmap_num = {len(maps)}, .bpp = 4, .cache = &cache}};", "",
        f"const lv_font_t neon_sign_{size} = {{.get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt, .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,",
        f"    .line_height = {line}, .base_line = {base}, .dsc = &dsc}};", ""]), "utf-8", newline="\n")
print(len(codes), "symbols:", ", ".join(n[10:] for n in names))
