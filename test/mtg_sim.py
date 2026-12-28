#!/usr/bin/env python3
"""Build the Magic screens on a computer, using the firmware's own drawing, menu and keyboard code.
    python3 test/mtg_sim.py        -> test/out/*.png and pass/fail checks  (needs gcc and Pillow)"""
import pathlib, re, subprocess, sys
from PIL import Image

root = pathlib.Path(__file__).resolve().parent.parent
main, out = root / "main", root / "test" / "out"
out.mkdir(exist_ok=True)

def cut(file, start, end):
    s = (main / file).read_text()
    a = s.index(start)
    return s[a:s.index(end, a)]

parts = [
    cut("gfx.inc", "enum { L_WHITE", "static const int s_level_frames"),
    "static int s_rot; static uint8_t *s_fbrow[HEIGHT]; static uint8_t s_pslot[4] = {3,2,1,0};\n"
    "static inline void rot_pt(int *x, int *y) { (void)x; (void)y; }\n",
    cut("gfx.inc", "static inline uint8_t fb_get", "/* ---------------- 5x7 font"),
    "static void fb_fill(int l) { for (int y = 0; y < HEIGHT; y++) memset(s_fbrow[y], l * 0x55, ROW_BYTES); }\n",
    cut("gfx.inc", "static uint32_t utf8_next", "/* ---------------- display update"),
    "#define HDR_H 96\n",
    "static void draw_status(void) {}\n",
    cut("app_ui.inc", "static void draw_header", '#include "net.inc"'),
]
tail = [
    cut("settings.inc", "#define KB_Y0", "static void settings_apply").replace("#define KB_LONG 64", "//"),
    cut("gutenberg.inc", "#define GS_Y0", "static void app_gutenberg"),
]
code = (root / "test" / "mtg_sim.c.in").read_text()
code = code.replace("//@DRAW@", "".join(parts)).replace("//@UI@", "".join(tail))
(out / "sim.c").write_text(code)
subprocess.run(["gcc", "-O1", "-g", "-Wall", "-Werror", "-Wno-unused-function",
                "-fsanitize=address,undefined", "-I", str(main), str(out / "sim.c"), str(main / "fonts.c"),
                "-o", str(out / "sim")], check=True)
r = subprocess.run([str(out / "sim"), str(out)])
for p in out.glob("*.pgm"):
    Image.open(p).save(p.with_suffix(".png")); p.unlink()
sys.exit(r.returncode)
