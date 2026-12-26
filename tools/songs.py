"""The songs, for gen_music.py: rock for the open roads, a synth pulse for the night. Title, Coast, Mesa, Night, City and Over began
as the Atari 7800 version's, whose tunes are kept; here all nine of the OPL2's channels play, and they have bridges. Pass and Moor are new.

A song is sections, played in order; the parts of a section play at once.

  chords  a bar each, between |
  lead    a tune: note:sixteenths, r for a rest; bars between |
  two     the second guitar: "twin" (a harmony under the lead), "echo" (the lead again, three sixteenths late),
          or bars' patterns, taken in turn: then the arpeggio's channel plays the fifth over it
  pad     the chord, held: the default where there's a tune. pad="" for none
  arp     patterns of 1 to 6, the chord's notes from its root up, on the channel the fifth would have
  counter or a second tune there, under the lead
  bass    patterns too. In a pattern, a character is a sixteenth: R root, O its octave, 5 fifth, 3 third,
          a a step up to the next chord's root, - hold, . rest
  kit     two lines: K kick, S snare, T M L toms / h hat, o open, C crash. Either may be a list, a bar each
  fill    the kit of the section's last bar
  ins     instruments, by part
  speed   frames a sixteenth: 5 is 180 beats a minute, 6 is 150, 7 is 129
"""
NONE = "................"
EIGHTS = "h.h.h.h.h.h.h.h."
DRIVE = "h.hhh.hhh.hhh.o."
OFF = "..o...o...o...o."
ROCK = "K.K.S..K..K.S..."
FOUR = "K...S...K...S..."
FAST = "K.S.K.S.K.S.KKS."
ROLL = "K.K.S.SSS.SSTTML"
CRASH = "C.h.h.h.h.h.h.h."
CHUG = "RRR.RRR.RRR.RR5R"
GALLOP = "R.RRR.RRR.RRO.RR"

RISE = "1.2.3.4.3.2.1.2."
SPIN = "1234543212345432"
SPARK = "4.5.6.5.4.5.6.5."
STABS = "x..x..x...x..x.."
PUSH = "..x...x...x...x."

# ---- The title: E minor, big and simple
TITLE_B = dict(chords="C|D|Em|G|C|D|Em|Em", two="twin", bass=["R.R.R.R.R.R.O.a."], kit=[ROCK, DRIVE], fill=[ROLL, NONE], ins=dict(two="brass", arp="sequence"), arp=[SPARK],
               lead="G5:6 E5:2 G5:4 C6:4|B5:2 A5:6 F#5:4 A5:4|B5:8 E6:6 D6:2|D6:4 B5:4 G5:8|C6:6 B5:2 C6:4 E6:4|D6:2 C6:2 A5:4 F#5:4 D6:4|E6:16|r:16")
TITLE = dict(speed=6, loop=1, ins=dict(lead="saw", two="stab", bass="growl"), sections=[
    dict(chords="Em|Em", pad="x-------x---x-x-", two=[CHUG], bass=["R...............", "R.......R...R.R."], kit=["K.......K.......", "h...h...h...h..."], fill=[ROLL, NONE]),
    dict(chords="Em|C|G|D|Em|C|D|B", two=[CHUG], bass=["R.RRR.RRR.RRR.a."], kit=[ROCK, EIGHTS], fill=[ROLL, NONE],
         lead="E5:3 G5:3 B5:4 A5:2 G5:2 A5:2|G5:3 E5:3 C5:4 E5:2 G5:4|B5:3 D6:3 B5:4 A5:2 G5:4|A5:6 F#5:2 D5:2 E5:2 F#5:4|"
              "E5:3 G5:3 B5:4 A5:2 B5:4|C6:3 B5:3 G5:4 E5:2 G5:4|A5:3 B5:3 D6:4 A5:2 D6:4|D#6:6 B5:2 F#5:4 B5:4"),
    TITLE_B,
    dict(chords="Am|C|G|D|Am|C|B|B", two="echo", bass=["R...R.R...R.R.a."], kit=["K...S...K.K.S...", OFF], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(lead="reed", two="epiano", arp="pluck"), arp=[SPIN],
         lead="C6:6 B5:2 A5:8|G5:4 E5:4 C6:8|B5:6 D6:2 G6:8|F#6:6 E6:2 D6:8|E6:4 D6:2 C6:6 A5:4|G5:4 C6:4 E6:8|D#6:8 F#6:8|B5:4 D#6:4 F#6:8"),
    TITLE_B])

# ---- Palm Coast: A major, top down
COAST_V = dict(chords="A|G|D|A|A|G|D|E", two=["R-R-..R-R-..5-..", "R-R-..R-R-..O-5-"], bass=["R.R.R.R.R.R.5.a."], kit=[ROCK, EIGHTS], fill=[ROLL, NONE],
               lead="E5:2 r:1 E5:3 A5:4 C#6:4 B5:2|B5:3 A5:3 G5:4 D5:4 r:2|F#5:2 r:1 F#5:3 A5:4 D6:4 C#6:2|C#6:3 B5:3 A5:8 r:2|"
                    "E5:2 r:1 E5:3 A5:4 C#6:4 E6:2|D6:3 B5:3 G5:4 B5:4 r:2|A5:3 D6:3 F#6:4 E6:2 D6:4|E6:12 r:4")
COAST_C = dict(chords="F#m|D|A|E|F#m|D|E|E", two="twin", bass=["R.RRR.RRR.RRR.a."], kit=["K.K.S..KK.K.S..K", DRIVE], fill=[ROLL, NONE], ins=dict(two="brass", arp="pluck"), arp=[RISE],
               lead="C#6:6 A5:2 F#5:4 A5:4|D6:6 C#6:2 A5:8|E6:6 C#6:2 A5:4 C#6:4|B5:12 G#5:4|C#6:6 A5:2 F#5:4 C#6:4|D6:4 E6:4 F#6:4 D6:4|E6:6 D6:2 B5:4 G#5:4|B5:8 E6:6 r:2")
COAST_S = dict(chords="D|A|E|F#m|D|A|B|E", two=[CHUG], bass=["R.RRO.RRR.RRO.5."], kit=[[FOUR, "K..KS...K.K.S..."], DRIVE], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(lead="saw", two="stab"),
               lead="F#6:3 E6:3 D6:2 A5:4 D6:4|C#6:3 E6:3 A6:4 E6:2 C#6:4|B5:2 E6:2 G#6:4 E6:4 B5:4|A5:2 C#6:2 F#6:4 C#6:4 A5:4|D6:2 E6:2 F#6:4 A6:4 F#6:4|"
                    "E6:3 C#6:3 A5:4 C#6:2 E6:4|D#6:4 F#6:4 B6:4 F#6:4|E6:8 G#6:4 E6:4")
COAST = dict(speed=6, loop=0, ins=dict(lead="brass", two="saw", bass="growl"), sections=[
    dict(chords="A|G|D|A", pad=STABS, two=["R-R-..R-R-..5-.."], bass=["R.R.R.R.R.R.5.a."], kit=[ROCK, CRASH], fill=[ROCK, EIGHTS]),
    COAST_V, COAST_C, COAST_V, COAST_C, COAST_S,
    dict(chords="D|E|D|E", pad=PUSH, two=[CHUG], bass=["R.RRO.RRR.RRO.5."], kit=[FOUR, OFF], fill=[ROLL, NONE], ins=dict(two="stab"))])

# ---- Red Mesa: E minor, fast and heavy
MESA_V = dict(chords="Em|Em|G|A|Em|Em|C|D", two=[CHUG, "RRR.RRR.R.5.O.5."], bass=["RRRRRRRRRRRRRRRR", "RRRRRRRRRRRRR.a."], kit=[FAST, EIGHTS], fill=[ROLL, NONE],
              lead="E5:2 E5:2 G5:2 E5:2 A5:2 G5:2 E5:4|r:4 D5:2 E5:6 B4:4|G5:2 G5:2 B5:2 G5:2 D6:4 B5:4|C#6:4 A5:4 E5:8|"
                   "E5:2 E5:2 G5:2 E5:2 A5:2 G5:2 E5:4|r:4 B5:2 A5:2 G5:4 E5:4|C6:4 G5:4 E5:4 G5:4|A5:4 D6:4 F#5:8")
MESA_C = dict(chords="C|D|Em|Em|Am|C|B|B", two="twin", bass=["R.RRR.RRR.RRR.RR"], kit=["K.K.S.K.K.K.S.K.", DRIVE], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(two="brass", arp="sequence"), arp=["1.1.3.1.4.1.3.1."],
              lead="E6:6 D6:2 C6:8|D6:6 C6:2 A5:8|B5:4 G5:4 E5:4 G5:4|B5:12 r:4|C6:6 B5:2 A5:4 C6:4|E6:8 G5:4 C6:4|D#6:8 F#5:4 B5:4|D#6:4 B5:4 F#6:8")
MESA = dict(speed=5, loop=1, ins=dict(lead="saw", two="stab", bass="growl"), sections=[
    dict(chords="Em|Em|G|A", pad="x-..............", two=[CHUG, "RRR.RRR.R.5.O.5."], bass=["R.......R......."], kit=[FAST, CRASH], fill=[ROLL, NONE]),
    MESA_V, MESA_C,
    dict(chords="Em|G|Em|A", pad=STABS, two=["R--R--R-O-5-3-R-"], bass=[GALLOP], kit=["K..KS..K..K.S...", EIGHTS], fill=[ROLL, NONE], ins=dict(two="saw")),
    dict(chords="Am|Am|Em|Em|C|D|B|B", two=["R-------R---R-R-"], bass=["R-------R-R-R-a."], kit=[["K.......S.......", "K..K....S.....K."], "h...h...h...o..."], fill=["S.SSS.SSTTMMLLLL", NONE],
         lead="A5:8 C6:4 E6:4|D6:4 C6:4 A5:8|G5:8 B5:4 E6:4|D6:4 B5:4 G5:8|C6:8 G5:4 C6:4|D6:8 A5:4 D6:4|D#6:8 B5:8|F#5:4 B5:4 D#6:4 F#6:4"),
    MESA_V, MESA_C])

# ---- Night Drive: A minor, a synth pulse
NIGHT_V = dict(chords="Am|Am|F|G", two="echo", arp=["1.3.4.3.1.3.4.3.", "1.3.4.6.4.3.1.3."], bass=[GALLOP], kit=[FOUR, OFF], fill=["K...S...K...S.SS", OFF], ins=dict(two="epiano"),
               lead="A5:12 G5:2 A5:2|E5:12 r:4|C6:6 B5:2 A5:4 F5:4|B5:6 D6:2 G5:8")
NIGHT = dict(speed=7, loop=1, ins=dict(lead="reed", two="sequence", bass="synbass", pad="strings"), sections=[
    dict(chords="Am|Am|F|G", pad="x---------------", arp=["6.......5......."], ins=dict(arp="bell"), two=["R.O.5.O.R.O.5.O."], bass=[GALLOP], kit=[FOUR, CRASH], fill=["K...S...K...S.SS", OFF]),
    NIGHT_V, NIGHT_V,
    dict(chords="F|G|Am|C|F|G|E|E", two=["ROR5ROR5ROR5RO5O"], bass=["R.RRR.RRR.RRR.a."], kit=["K...S..KK...S...", DRIVE], fill=[ROLL, NONE], ins=dict(arp="horn"),
         counter="F4:8 C5:8|G4:8 D5:8|E5:8 C5:8|G4:8 E5:8|F4:8 A4:8|D5:8 B4:8|E5:8 G#4:8|B4:8 G#4:8",
         lead="A5:6 C6:2 F6:8|D6:6 B5:2 G5:8|C6:4 E6:8 C6:4|G5:4 C6:4 E6:8|A5:6 C6:2 F6:4 E6:4|D6:6 E6:2 D6:4 B5:4|E6:8 B5:8|G#5:8 E6:8"),
    dict(chords="Dm|F|Am|Am|Dm|F|E|E", two="echo", bass=["R-------R---R---"], kit=["K.......K.......", "..h...h...h...h."], fill=["K...S...K.S.SSSS", OFF], ins=dict(lead="glass", two="vibes", arp="pluck"), arp=[SPIN],
         lead="F5:6 A5:2 D6:8|C6:6 A5:2 F5:8|E5:4 A5:4 C6:8|C6:4 A5:4 E5:8|F5:4 A5:4 D6:4 F6:4|E6:2 C6:6 A5:8|G#5:6 B5:2 E6:8|D6:4 B5:4 G#5:8"),
    NIGHT_V])

# ---- Neon City: D minor, with a strut
CITY_V = dict(chords="Dm|Dm|Bb|C|Dm|Dm|Bb|A", two=["..R...R-..R...5-"], bass=["R..R..R.O.R.5.a."], kit=["K..KS.....K.S..K", "h.hhh.hoh.hhh.o."], fill=[ROLL, NONE],
              lead="D5:2 F5:2 A5:3 r:1 A5:2 G5:2 F5:2 G5:2|A5:3 C6:3 D6:6 r:4|D6:2 C6:2 Bb5:3 r:1 Bb5:2 A5:2 F5:4|G5:3 E5:3 C5:4 E5:2 G5:4|"
                   "D5:2 F5:2 A5:3 r:1 A5:2 C6:2 D6:2 F6:2|E6:3 D6:3 A5:6 r:4|Bb5:3 D6:3 F6:4 D6:2 Bb5:4|C#6:6 A5:2 E5:4 A5:4")
CITY_C = dict(chords="Bb|C|Dm|F|Bb|C|A|A", two="twin", bass=["R.RRR.RRR.RRR.a."], kit=["K.K.S..KK.K.S..K", DRIVE], fill=[ROLL, NONE], ins=dict(two="brass", arp="sequence"), arp=["1.23.21.3.42.31."],
              lead="F5:4 Bb5:4 D6:8|E6:6 D6:2 C6:8|D6:4 A5:4 F5:4 A5:4|C6:12 A5:4|D6:6 C6:2 Bb5:4 D6:4|E6:4 G6:4 E6:4 C6:4|C#6:8 A5:4 E6:4|E6:12 r:4")
CITY = dict(speed=6, loop=1, ins=dict(lead="brass", two="saw", bass="growl"), sections=[
    dict(chords="Dm|Dm|Bb|C", pad="x...x.....x..x..", two=["..R...R-..R...5-"], bass=["R..R..R.O.R.5.a."], kit=["K..KS.....K.S..K", CRASH], fill=[ROLL, NONE]),
    CITY_V, CITY_C,
    dict(chords="Gm|Gm|Dm|Dm|Eb|F|A|A", two="echo", bass=["R..R..O.R..R5.O."], kit=["K..KS..K..K.S...", "h.hhh.hoh.hhh.o."], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(lead="saw", two="epiano", arp="pluck"), arp=["..1.3..4..3.1..3"],
         lead="Bb5:3 D6:3 G6:4 D6:2 Bb5:4|A5:2 G5:6 D5:8|A5:3 D6:3 F6:4 D6:2 A5:4|F5:2 E5:2 D5:4 A5:8|G5:4 Bb5:4 Eb6:8|F6:6 C6:2 A5:8|E6:6 C#6:2 A5:8|C#6:4 E6:4 A6:8"),
    CITY_C])

# ---- Pine Pass: D major, high and clear
PASS_V = dict(chords="D|A|Bm|G|D|A|G|A", two="echo", bass=["R.R.R.R.R.R.5.a."], kit=[ROCK, EIGHTS], fill=[ROLL, NONE], arp=[RISE], ins=dict(two="vibes", arp="musicbox"),
              lead="F#5:4 A5:4 D6:6 C#6:2|C#6:6 B5:2 A5:8|B5:4 D6:4 F#6:6 E6:2|D6:6 B5:2 G5:8|F#5:4 A5:4 D6:4 F#6:4|E6:6 C#6:2 A5:8|G5:4 B5:4 D6:4 G6:4|E6:12 r:4")
PASS_C = dict(chords="G|A|F#m|Bm|G|A|D|D", two="twin", bass=["R.RRR.RRR.RRR.a."], kit=["K.K.S..KK.K.S..K", DRIVE], fill=[ROLL, NONE], arp=[SPARK], ins=dict(lead="brass", two="horn", arp="pluck"),
              lead="B5:4 D6:4 G6:8|E6:6 C#6:2 A5:8|A5:4 C#6:4 F#6:8|F#6:4 D6:4 B5:8|G6:6 F#6:2 D6:4 B5:4|C#6:4 E6:4 A6:8|F#6:8 D6:8|D6:12 r:4")
PASS = dict(speed=6, loop=1, ins=dict(lead="saw", two="saw", bass="growl"), sections=[
    dict(chords="D|A|Bm|G", pad="x---------------", arp=[SPIN], ins=dict(arp="musicbox", two="horn"), two=["R---------------"], bass=["R-------R---5-a."], kit=["K.......K.......", "h...h...h...h..."], fill=[ROLL, NONE]),
    PASS_V, PASS_C, PASS_V, PASS_C,
    dict(chords="Bb|C|D|D|Bb|C|A|A", two=[CHUG], bass=["R.RRO.RRR.RRO.5."], kit=[FOUR, OFF], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(two="stab"),
         lead="D6:6 F6:2 Bb5:8|E6:6 G6:2 C6:8|F#6:8 D6:4 A5:4|D6:12 r:4|F6:6 D6:2 Bb5:8|G6:6 E6:2 C6:8|E6:8 C#6:8|A5:4 C#6:4 E6:8"),
    PASS_C])

# ---- Foggy Moor: D minor, slower, and not much to hold on to
MOOR_A = dict(chords="Dm|C|G|Dm|Bb|C|Am|A", two="echo", bass=["R-----R-R---5-a-"], kit=[["K.....K.S.......", "K..K....S..s..K."], "h.h.h.h.h.h.h.o."], fill=["K.....K.S..sS.TM", NONE],
              arp=["1..3..4..3..2.3.", "1..3..4..6..4.3."], ins=dict(arp="vibes", two="glass"),
              lead="D5:6 F5:2 A5:8|G5:6 E5:2 C5:8|B4:4 D5:4 G5:8|F5:6 E5:2 D5:8|D5:4 F5:4 Bb5:8|G5:4 C6:4 E6:8|C6:6 B5:2 A5:8|C#6:8 E6:8")
MOOR_B = dict(chords="F|C|Dm|Am|Bb|F|G|A", two="twin", bass=["R.R.R-R.R.R.5-a."], kit=[["K...S..KK...S...", "K..KS...K.K.S..s"], DRIVE], fill=[ROLL, NONE], arp=[RISE], ins=dict(lead="horn", two="reed", arp="pluck"),
              lead="C6:6 A5:2 F5:8|E5:4 G5:4 C6:8|D6:6 A5:2 F5:8|E5:4 A5:4 C6:8|D6:4 F6:4 Bb5:8|A5:4 C6:4 F6:8|B5:4 D6:4 G6:8|E6:8 C#6:8")
MOOR = dict(speed=7, loop=1, ins=dict(lead="reed", two="glass", bass="roundbass", pad="strings"), sections=[
    dict(chords="Dm|Dm|G|A", pad="x---------------", arp=["4.....3.....1..."], ins=dict(arp="bell"), two=["R---------------"], bass=["R---------------"], kit=["K.......K..K....", "....h.......h..."], fill=["K...S...K.S.SSTM", NONE]),
    MOOR_A, MOOR_B, MOOR_A,
    dict(chords="Bb|C|Dm|G|Bb|C|A|A", two=["R---R-R---R-5---"], bass=["R.RR..R.R.RR..a."], kit=["K..KS..K..K.S...", DRIVE], fill=["S.SSS.SSTTMMLLLL", NONE], ins=dict(two="saw", arp="glass", lead="flute"),
         counter="D5:16|E5:16|F5:8 A5:8|B4:16|D5:16|G5:16|E5:16|C#5:16",
         lead="F6:6 D6:2 Bb5:8|G6:6 E6:2 C6:8|A5:4 D6:4 F6:8|D6:6 B5:2 G5:8|D6:4 F6:4 Bb6:8|G6:8 E6:8|C#6:4 E6:4 A6:8|E6:12 r:4"),
    MOOR_B])

# ---- Out of time: once
OVER = dict(speed=7, loop=0, ins=dict(lead="brass", two="brass", bass="growl"), sections=[
    dict(chords="C|D|Em|Em", lead="E5:4 G5:4 C6:8|D6:4 A5:4 F#5:8|G5:4 F#5:4 E5:8|E5:16", two="twin", bass=["R-------R---5---", "R-------R---a---", "R---5---R-------", "R---------------"],
         kit=["K.......S.......", "h...h...h...h..."], fill=["K...............", "C..............."])])

SONGS = dict(Title=TITLE, Coast=COAST, Mesa=MESA, Night=NIGHT, Over=OVER, City=CITY, Pass=PASS, Moor=MOOR)
