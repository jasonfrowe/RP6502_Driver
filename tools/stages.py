"""The stages: their looks and their roads. The roads, the clock and the scenery are the Atari 7800 version's, unchanged.

A road is sections of (segments, curve, grade, scenery). A segment is about 6 m, and the car does 11 a second flat out.
  curve    right is positive: to 127. 30 is a gentle bend, 60 wants a little less than top speed, 120 half of it
  grade    up is positive. 20 is a slope, 60 a steep one. The road eases from one section to the next
  scenery  a name in PATTERNS
time is the clock at the start of a game that begins there (the first's, but in the tests), and extra what its gate adds.
The last 28 segments have nothing tall beside them, and the first stretch nothing low: that's when the pictures change.

Colours are RRGGBB. road and verge are the light and the dark stripe's, kerb its two colours. sky goes from the top down to the
horizon, and what's far off fades to the haze, by as much as fade. far: the mountains' mass, lit side (or windows) and front.
"""
R, L, FAR = 0x80, 0x40, 0x20
TALL, LOW, CHEVL, CHEVR, GATE = 2, 3, 4, 5, 6
# what stands at each of 8 places, two segments apart
PATTERNS = dict(
    open=[TALL | R, 0, LOW | L, 0, TALL | L | FAR, 0, LOW | R, 0],
    avenue=[TALL | R | L, 0, 0, LOW | R | L | FAR, TALL | R | L, 0, 0, LOW | R | L | FAR],
    street=[TALL | R | L, 0, LOW | R | FAR, 0, 0, LOW | L | FAR, 0, 0],
    right=[CHEVR | L, TALL | R, CHEVR | L, 0, CHEVR | L, LOW | R, CHEVR | L, 0],
    left=[CHEVL | R, TALL | L, CHEVL | R, 0, CHEVL | R, LOW | L, CHEVL | R, 0],
    tall=[TALL | R, 0, 0, TALL | L, 0, 0, TALL | R | FAR, TALL | L | FAR],
    low=[LOW | R | L, 0, LOW | R, LOW | L | FAR, LOW | R | L, 0, LOW | L, LOW | R | FAR],
    posts=[LOW | R | L, 0] * 4,
    lamps=[TALL | R, LOW | L, 0, LOW | R, TALL | L, LOW | R, 0, LOW | L],
    gate=[GATE | R | L] * 8,
)
NAMES = list(PATTERNS)

STAGES = [
    dict(name="PALM COAST", tall="palm", low="bush", mountains="hills", song="Coast", time=80, extra=62, sight=25,
         road=("6a6a70", "646469"), verge=("8cc63f", "7ab534"), kerb=("d8263c", "f8f8f8"), line="ffffff",
         sky=("2a6fdc", "5aa8f4", "bfeaff"), haze="c4ecff", far=("4f9a8c", "74bfae", "3f8a4c"), fade=0.55, orb="sun",
         script=[(40, 0, 0, "tall"), (45, 40, 0, "open"), (30, 0, 26, "open"), (30, 0, -26, "low"), (20, -40, 0, "left"), (30, -75, 0, "left"), (25, 0, 0, "avenue"),
                 (20, 45, 12, "right"), (35, 85, 0, "right"), (30, 0, -20, "open"), (40, -35, 18, "low"), (45, 45, -14, "avenue"), (15, -50, 0, "left"), (30, -90, 0, "left"),
                 (30, 0, 34, "open"), (30, 0, -34, "avenue"), (40, 30, 0, "low")]),
    dict(name="RED MESA", tall="cactus", low="rock", mountains="mesa", song="Mesa", time=75, extra=70, sight=25,
         road=("625c5c", "5b5555"), verge=("d8983c", "cb8a30"), kerb=("b83a20", "f4ece0"), line="fff4e0",
         sky=("4a1e5c", "d0505a", "ffd070"), haze="ffc878", far=("a83c22", "d86a3c", "7a2418"), fade=0.55, orb="setting",
         script=[(30, 0, 0, "tall"), (30, 0, 40, "low"), (30, 30, -40, "open"), (20, 50, 0, "right"), (38, 98, 0, "right"), (30, 0, 30, "open"), (30, -30, -30, "low"),
                 (20, -60, 0, "left"), (40, -105, 0, "left"), (30, 0, 48, "open"), (30, 0, -48, "open"), (45, 65, 20, "right"), (45, -65, -20, "left"), (30, 0, 0, "low"),
                 (15, 60, 0, "right"), (35, 110, 0, "right"), (30, 0, 0, "low")]),
    dict(name="PINE PASS", tall="pine", low="rock", mountains="peaks", song="Pass", time=75, extra=68, sight=25,
         road=("707078", "696971"), verge=("f4f8ff", "dfe8f6"), kerb=("2f62d8", "ffffff"), line="ffd23c",
         sky=("1c4fb8", "4f8ee8", "c8e4ff"), haze="dcebfb", far=("5a78a8", "f4faff", "3c5888"), fade=0.6, orb="cloud",
         script=[(25, 0, 0, "tall"), (40, 60, 40, "right"), (15, -50, 30, "left"), (32, -105, 0, "left"), (35, 0, -56, "open"), (15, 60, 0, "right"), (35, 112, 0, "right"),
                 (30, -40, 50, "avenue"), (30, 40, -50, "open"), (15, -60, 20, "left"), (38, -115, 0, "left"), (30, 0, 60, "low"), (25, 0, -60, "avenue"),
                 (24, 95, -20, "right"), (26, -100, 30, "left"), (26, 95, 0, "right"), (30, 0, -40, "open"), (30, 0, 0, "low")]),
    dict(name="FOGGY MOOR", tall="pine", low="bush", mountains="mist", song="Moor", time=75, extra=61, sight=7,
         road=("4c4e52", "46484c"), verge=("4c7a34", "42702c"), kerb=("a83040", "d8d8d8"), line="e8e8e8",
         sky=("34435a", "7e909e", "d2d6d0"), haze="d2d6d0", far=("b4bfc0", "9aa9ae", "bcc6c6"), fade=1.0, orb="veiled",
         script=[(35, 0, 0, "tall"), (45, 40, 0, "open"), (40, -45, 0, "left"), (30, 0, 26, "open"), (30, 0, -26, "low"), (50, 62, 0, "right"), (30, 0, 0, "avenue"),
                 (50, -64, 0, "left"), (40, 50, 20, "right"), (40, -50, -20, "left"), (40, 0, 0, "low"), (45, 66, 0, "right"), (45, -66, 0, "left"), (30, 0, 0, "low")]),
    dict(name="NIGHT DRIVE", tall="lamp", low="post", mountains="town", song="Night", time=75, extra=66, sight=25,
         road=("2c2e3a", "282a35"), verge=("141a24", "10151e"), kerb=("50566a", "343848"), line="f0f0ff",
         sky=("02020c", "0a0c34", "2c2c78"), haze="1a1c4a", far=("14143a", "ffd050", "e06050"), fade=0.6, orb="moon",
         script=[(30, 0, 0, "tall"), (45, 45, 0, "posts"), (40, -75, 0, "left"), (30, 0, 30, "lamps"), (30, 0, -30, "lamps"), (15, 60, 0, "right"), (40, 116, 0, "right"),
                 (15, -60, 0, "left"), (40, -120, 0, "left"), (30, 0, 20, "posts"), (35, 70, -20, "right"), (20, 0, 20, "posts"),
                 (20, -100, 0, "left"), (22, 105, 0, "right"), (22, -105, 0, "left"), (22, 105, 0, "right"), (30, 0, 0, "lamps"),
                 (30, 0, 0, "posts")]),
    dict(name="NEON CITY", tall="tower", low="lantern", mountains="town", song="City", time=81, extra=72, sight=25,
         road=("3a3648", "353142"), verge=("4a1c80", "3c1670"), kerb=("ff50c8", "40d8ff"), line="ffffff",
         sky=("240a48", "8c2080", "ff9a70"), haze="d06090", far=("38104c", "ffe070", "50e0ff"), fade=0.55, orb="neon",
         script=[(30, 0, 0, "tall"), (40, 100, 0, "right"), (42, -100, 0, "left"), (30, 0, 50, "street"), (30, 60, -50, "open"), (15, -60, 0, "left"), (38, -124, 0, "left"),
                 (30, 0, 0, "street"), (15, 70, 20, "right"), (38, 126, 0, "right"), (30, -50, -20, "street"), (30, 50, 40, "street"), (20, 0, -40, "street"),
                 (18, 112, 0, "right"), (20, -118, 0, "left"), (20, 118, 0, "right"), (20, -118, 0, "left"), (20, 118, 0, "right"), (20, -112, 0, "left"), (40, 0, 0, "low")]),
]


def length(st):
    return sum(s[0] for s in st["script"])


def script(st):
    """Four bytes a section, ended by a 0: straight on"""
    assert st["script"][-1][0] >= 28 and st["script"][-1][3] in ("low", "posts")     # (track.c: the next stage comes in then)
    s = [2, 0, 0, NAMES.index("gate") * 8]      # the gate into it. A game that starts here leaves that out
    for n, c, g, p in st["script"]:
        s += [n, c & 255, g & 255, NAMES.index(p) * 8]
    assert len(s) < 128
    return bytes(s + [0] * (128 - len(s)))
