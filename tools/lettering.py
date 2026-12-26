"""The text's font, 8 x 8, with a palette for each of its lines, and the banners. For gen_art.py.

The screen has a mode 1 for each line, so a colour can be another one on each line of a character: that's what shades the letters
and the panels. An index that's clear on some lines makes a panel's edge."""
import numpy as np

# Rows from the top, a bit a pixel, the left one the highest
GLYPHS = {
    "A": "1C 36 63 63 7F 63 63", "B": "7E 63 63 7E 63 63 7E", "C": "1E 33 60 60 60 33 1E", "D": "7C 66 63 63 63 66 7C",
    "E": "7F 60 60 7E 60 60 7F", "F": "7F 60 60 7E 60 60 60", "G": "1F 30 60 67 63 33 1F", "H": "63 63 63 7F 63 63 63",
    "I": "3F 0C 0C 0C 0C 0C 3F", "J": "0F 03 03 03 03 63 3E", "K": "63 66 6C 78 7C 6E 67", "L": "60 60 60 60 60 60 7F",
    "M": "63 77 7F 7F 6B 63 63", "N": "63 73 7B 7F 6F 67 63", "O": "3E 63 63 63 63 63 3E", "P": "7E 63 63 63 7E 60 60",
    "Q": "3E 63 63 63 6F 66 3D", "R": "7E 63 63 67 7C 6E 67", "S": "3C 66 60 3E 03 63 3E", "T": "3F 0C 0C 0C 0C 0C 0C",
    "U": "63 63 63 63 63 63 3E", "V": "63 63 63 77 3E 1C 08", "W": "63 63 6B 7F 7F 77 63", "X": "63 77 3E 1C 3E 77 63",
    "Y": "33 33 33 1E 0C 0C 0C", "Z": "7F 07 0E 1C 38 70 7F",
    "0": "1C 26 63 63 63 32 1C", "1": "0C 1C 0C 0C 0C 0C 3F", "2": "3E 63 07 1E 3C 70 7F", "3": "3F 06 0C 1E 03 63 3E",
    "4": "0E 1E 36 66 7F 06 06", "5": "7E 60 7E 03 03 63 3E", "6": "1E 30 60 7E 63 63 3E", "7": "7F 63 06 0C 18 18 18",
    "8": "3E 63 63 3E 63 63 3E", "9": "3E 63 63 3F 03 06 3C",
    "!": "1C 1C 1C 18 18 00 18", "'": "0C 0C 18 00 00 00 00", ".": "00 00 00 00 00 18 18", ",": "00 00 00 00 18 18 30",
    ":": "00 18 18 00 18 18 00", "-": "00 00 00 3E 00 00 00", "+": "00 0C 0C 3F 0C 0C 00", "/": "03 06 06 0C 18 18 30",
    ">": "30 38 3C 3E 3C 38 30", "<": "06 0E 1E 3E 1E 0E 06", "^": "00 08 1C 3E 7F 00 00", "~": "00 00 7F 3E 1C 08 00", "*": "08 1C 7F 3E 3E 36 22", "x": "00 00 36 1C 1C 36 00",
    "?": "3E 63 07 0E 0C 00 0C", "_": "00 00 00 00 00 00 7F", "(": "0C 18 30 30 30 18 0C", ")": "18 0C 06 06 06 0C 18",
}
# The codes under 32 (src/hud.c has them too)
BAR, SLANT_L, SLANT_R, SEG, CORNER = 1, 10, 14, 18, 19        # 9 fills; 4 rows; 4 rows; -; top left, top right, bottom left, bottom right
STEM = 23                                                     # a stopwatch: 4


def glyphs():
    a = np.zeros((128, 8), np.uint8)
    for ch, rows in GLYPHS.items():
        a[ord(ch), :7] = [int(v, 16) for v in rows.split()]
        if ch.isalpha() and ch != "x" and ch != "X":
            a[ord(ch.lower())] = a[ord(ch)]
    for n in range(9):
        a[BAR + n, 2:6] = 0xFF00 >> n & 0xFF
    for r in range(4):
        for l in range(8):
            y = min(27, max(0, 8 * r - 4 + l))
            left = 0xFF00 >> (8 - y // 4) & 0xFF
            a[SLANT_R + r, l], a[SLANT_L + r, l] = left, left ^ 0xFF
    a[SEG, 1:7] = [0x77, 0x77, 0x77, 0xEE, 0xEE, 0xEE]
    top = [0, 0, 0, 0, 0, 0x1F, 0x3F, 0x7F]
    flip = lambda v: int(f"{v:08b}"[::-1], 2)
    a[CORNER], a[CORNER + 1] = top, [flip(v) for v in top]
    a[CORNER + 2], a[CORNER + 3] = top[::-1], [flip(v) for v in top[::-1]]
    watch = ["......####......", ".......##...#...", ".....######.##..", "...###....###...", "...#...##...#...", "..#....##....#..", "..#....##....#..", "..#....###...#..",
             "..#.....###..#..", "..#..........#..", "...#........#...", "...###....###...", ".....######.....", "................", "................", "................"]
    bits = np.array([[c == "#" for c in row] for row in watch])
    for k in range(4):
        a[STEM + k] = np.packbits(bits[k // 2 * 8:k // 2 * 8 + 8, k % 2 * 8:k % 2 * 8 + 8], axis=1).ravel()
    return a.T                          # as mode 1 has it: every glyph's first line, then every one's second


def palettes(rgb, mix, rgb555):
    """16 colours for each of the 8 lines: C_NONE... in src/game.h"""
    ramp = lambda *c: lambda l: (lambda t: mix(rgb(c[int(t)]), rgb(c[min(int(t) + 1, len(c) - 1)]), t % 1))(min(l, 6) / 6 * (len(c) - 1))
    high, low, trim, cap = rgb("34406e"), rgb("10142e"), rgb("46b8ff"), rgb("10142e")
    out = []
    for l in range(8):
        only = lambda c, on: rgb555(c) if on else 0
        pal = [0,
               rgb555(mix(high, rgb("7c90d0"), .6) if l == 4 else high),           # a panel's top half row, and two rows down it
               rgb555(mix(high, low, l / 16)), rgb555(mix(high, low, (l + 8) / 16)),
               rgb555(trim if l == 7 else low),                                     # its last
               only(trim if l == 5 else cap, l >= 5), only(trim if l == 2 else cap, l <= 2),  # a small panel's edges
               rgb555(cap)]
        pal += [rgb555(f(l)) for f in (ramp("ffffff", "f4f8ff", "9cb4dc"), ramp("fff8b0", "ffd030", "f08010"), ramp("ff9880", "ff4030", "c01030"),
                                       ramp("d8ffff", "60e0ff", "2890e8"), ramp("e8ffa0", "70e840", "18a048"), ramp("9ca8d0", "7c88b4"))]
        trough = rgb("384470") if 2 <= l <= 5 else low
        pal += [rgb555(trough), rgb555(trim if l == 7 else trough)]
        out.append(pal)
    return out


# In the order of src/game.h's BANNER_
BANNERS = [("3", "gold"), ("2", "gold"), ("1", "gold"), ("GO!", "green"), ("EXTRA TIME!", "gold"), ("TIME'S UP!", "red"), ("HIGH SCORE!", "gold"), ("PAUSED", "ice"),
           ("YOU WIN!", "gold"), ("YOU LOSE", "ice"), ("MATCH WON!", "gold"), ("MATCH LOST", "red"),
           ("PALM COAST", "ice"), ("RED MESA", "gold"), ("PINE PASS", "ice"), ("FOGGY MOOR", "ice"), ("NIGHT DRIVE", "violet"), ("NEON CITY", "violet")]
THEMES = dict(gold=("fffbd0", "ffd838", "e06000"), green=("f0ffc0", "80f040", "089048"), red=("ffd8b0", "ff5030", "a80830"),
              ice=("ffffff", "a0e0ff", "2860d8"), violet=("ffe0ff", "ff70d0", "6830e0"))
BANNER_W, BANNER_H = 256, 24
