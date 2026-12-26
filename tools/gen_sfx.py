#!/usr/bin/env python3
"""Generate 6502 Driver's sound effects: PSG streams, and PCM samples.

An effect is one or two PSG voices, each a list of steps (step_t in src/sfx.c): so many
60 Hz frames with the channel's registers set one way and its pitch sliding. The big
moments are samples instead. From RP Mega Racer's.

The PSG's channels 0-3 are the engines' and the tyres' (src/engine.c); the effects have 4-7.

Writes:
  music/sfx.bin          the PSG streams, loaded at XRAM_SFX_DATA
  src/gen/sfx_ids.h      an id per effect, its lane and its voices' offsets
  music/pcm/<name>.wav   the samples, 22050 Hz mono, 16-bit: the build packs these (mkpcm.py),
                         so they can be edited or replaced. Existing ones are kept without --pcm.

Usage: python3 tools/gen_sfx.py [--pcm]
"""

import math
import random
import struct
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RATE = 22050

SINE, SQUARE, SAW, TRI, NOISE = range(5)
RESTART = 0x80

# The PSG's tables: levels, and the ms that a full change of volume takes.
LEVEL = [256, 204, 168, 142, 120, 102, 86, 73, 61, 50, 40, 31, 22, 14, 7, 0]
ATTACK = [2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000]
DECAY = [6, 24, 48, 72, 114, 168, 204, 240, 300, 750, 1500, 2400, 3000, 9000, 15000, 24000]


class Voice:
    """level and sustain: 0 loud to 15 silent. attack, decay, release: 0 fast to 15 slow."""

    def __init__(self, wave, level, attack=0, sustain=15, decay=8, release=3, duty=255, pan=0):
        self.regs = dict(wave=wave, level=level, attack=attack, sustain=sustain, decay=decay, release=release,
                         duty=duty, pan=pan)
        self.steps = []

    def to(self, hz, frames, end=None, new=False, **regs):
        """Hold hz for some frames, or slide to end over them. new starts a new note."""
        self.regs.update(regs)
        slide = round((end - hz) * 3 / frames) if end else 0
        self.steps.append((frames, slide, round(hz * 3), new or not self.steps, dict(self.regs)))
        return self

    def notes(self, freqs, frames):
        for f in freqs:
            self.to(f, frames, new=True)
        return self

    def louder(self, gain):
        """The same voice, its levels as near to gain times as loud as they go."""
        def level(n):
            return min(range(16), key=lambda i: abs(LEVEL[i] - LEVEL[n] * gain)) if n < 15 else 15
        v = Voice(**self.regs)
        v.steps = [(*s[:4], dict(s[4], level=level(s[4]["level"]), sustain=level(s[4]["sustain"]))) for s in self.steps]
        return v

    def stream(self):
        out = b""
        for frames, slide, freq, new, r in self.steps:
            assert 0 < frames < 128 and 0 <= freq + slide * frames < 65536 and -32768 <= slide < 32768
            out += struct.pack("<BhHBBBBB", frames | (RESTART if new else 0), slide, freq, r["duty"],
                               r["level"] << 4 | r["attack"], r["sustain"] << 4 | r["decay"],
                               r["wave"] << 4 | r["release"], (r["pan"] * 2 & 0xFE) | 1)
        return out + b"\0"

    def render(self):
        """What the PSG makes of it, near enough, at RATE."""
        rng, out, vol, phase, state = random.Random(1), [], 0.0, 0.0, "a"
        spf = RATE // 60
        tail = (0, 0, self.steps[-1][2], False, dict(self.steps[-1][4]))
        for frames, slide, freq, new, r in self.steps + [tail]:
            if new:
                state = "a"
            if frames == 0:
                state, frames = "r", DECAY[r["release"]] * 60 // 1000 + 1
            top, low, w, d = LEVEL[r["level"]], LEVEL[r["sustain"]], r["wave"], r["duty"] / 256
            up, down = 256000 / ATTACK[r["attack"]] / RATE, 256000 / DECAY[r["decay" if state != "r" else "release"]] / RATE
            for k in range(frames * spf):
                phase = (phase + (freq + slide * (k // spf)) / 3 / RATE) % 1
                if w == NOISE:
                    s = rng.uniform(-1, 1) if phase <= d else -1
                elif w == SQUARE:
                    s = 1 if phase <= d else -1
                elif w == SAW:
                    s = 1 - 2 * phase if phase <= d else -1
                elif abs(phase - 0.5) > d / 2:
                    s = -1
                else:
                    s = -math.cos(2 * math.pi * phase) if w == SINE else 1 - 4 * abs(phase - 0.5)
                out.append(s * vol / 256)
                if state == "a":
                    vol += up
                    if vol >= top:
                        vol, state = top, "d"
                else:
                    vol = max(vol - down, low if state == "d" else 0)
        return out


def add(*parts):
    """Lists of samples together, the shorter ones ending early."""
    out = [0.0] * max(map(len, parts))
    for p in parts:
        for i, v in enumerate(p):
            out[i] += v
    return out


def loudness(x):
    """The RMS of the loudest 50 ms."""
    n, best = RATE // 20, 0
    x = x + [0.0] * max(0, n - len(x))
    for i in range(0, len(x) - n + 1, n // 3):
        w = x[i:i + n]
        m = sum(w) / n
        best = max(best, sum((v - m) ** 2 for v in w) / n)
    return math.sqrt(best)


def matched(voices, target):
    """The voices as loud as target: between them their levels only say how they balance."""
    gain, best = 1.0, (1e9, voices)
    for _ in range(4):
        now = [v.louder(gain) for v in voices]
        got = loudness(add(*(v.render() for v in now))) * 32767 * 63 / 256
        best = min(best, (abs(got - target), now), key=lambda t: t[0])
        gain *= target / got
    return best[1]


# ---------------------------------------------------------------- the PSG's

def beep():
    return (Voice(SQUARE, 7, sustain=9, decay=8, release=6, duty=120).to(440, 12),
            Voice(SINE, 6, sustain=8, decay=8, release=6).to(440, 12))


def go():
    return (Voice(SQUARE, 6, sustain=8, decay=9, release=8, duty=120).to(880, 34),
            Voice(SINE, 5, sustain=8, decay=9, release=8).to(1318.5, 34))


def passing(n):
    return (Voice(SQUARE, 9, sustain=14, decay=5, release=6, duty=80).notes(n, 3),
            Voice(TRI, 7, sustain=13, decay=5, release=6).notes([f * 2 for f in n], 3))


def overtake():
    return passing((587.33, 880))


def close():
    """A close pass: one note more, and higher"""
    return passing((659.25, 987.77, 1318.5))


def goal():
    """Through a gate"""
    n = (523.25, 659.25, 783.99, 1046.5, 783.99, 1046.5)
    return (Voice(SQUARE, 6, sustain=11, decay=7, release=9, duty=100, pan=-16).notes(n, 5),
            Voice(TRI, 5, sustain=10, decay=7, release=9, pan=16).notes([f * 1.5 for f in n], 5))


def move():
    return Voice(SINE, 8, sustain=13, decay=2, release=2).to(740, 2),


def kerb():
    """Over the kerb: two knocks"""
    return Voice(TRI, 5, sustain=14, decay=4, release=4).to(120, 3, 70).to(105, 3, 60, new=True),


# The lanes: two PSG voices each, and one lane's effects cut off no other's. Each effect with its loudness.
PSG = [
    ("CHIME", ((beep, 2600), (go, 3000), (overtake, 1900), (close, 2300), (goal, 3000), (move, 1100))),
    ("HIT", ((kerb, 1300),)),
]


# ---------------------------------------------------------------- samples

def sweep(a, b, n, curve=1.0):
    """The phase of a tone going from a to b Hz over n samples."""
    out, p = [], 0.0
    for i in range(n):
        p += 2 * math.pi * a * (b / a) ** ((i / n) ** curve) / RATE
        out.append(p)
    return out


def lowpass(x, a, b):
    """Two poles, the cutoff going from a to b Hz."""
    out, p, q = [], 0.0, 0.0
    for i, v in enumerate(x):
        g = 1 - math.exp(-2 * math.pi * a * (b / a) ** (i / len(x)) / RATE)
        p += g * (v - p)
        q += g * (p - q)
        out.append(q)
    return out


def noise(n, seed):
    r = random.Random(seed)
    return [r.gauss(0, 1) for _ in range(n)]


def fall(i, tau):
    return math.exp(-i / RATE / tau)


def blast(secs, f0, f1, c0, c1, tau, seed):
    """An explosion: noise that darkens as it dies, over a falling thump."""
    n = int(secs * RATE)
    body = [v * fall(i, tau) / math.sqrt(c0 * (c1 / c0) ** (i / n)) for i, v in enumerate(lowpass(noise(n, seed), c0, c1))]
    top = max(map(abs, body))
    thump, crack = sweep(f0, f1, n, 0.5), noise(n, seed + 1)
    return [math.tanh(1.5 * (body[i] / top + 0.8 * math.sin(thump[i]) * fall(i, tau * 1.1) + 0.15 * crack[i] * fall(i, 0.012)))
            for i in range(n)]


def after(secs, gain, x):
    return [0.0] * int(secs * RATE) + [gain * v for v in x]


def crash():
    """A blast, and the bits coming down."""
    x = blast(1.25, 190, 30, 6000, 150, 0.3, 11)
    r = random.Random(5)
    bits = [0.0] * len(x)
    for _ in range(14):
        at, hz, g = int(r.uniform(0.18, 0.95) * RATE), r.uniform(900, 3200), r.uniform(0.05, 0.16)
        for i in range(min(1800, len(x) - at)):
            bits[at + i] += g * fall(i, 0.018) * math.sin(2 * math.pi * hz * i / RATE) * math.sin(3.7 * math.pi * hz * i / RATE)
    return add(x, bits)


def thud():
    """Car on car: a short thump, and sheet metal."""
    n = int(0.3 * RATE)
    low, hiss = sweep(170, 55, n, 0.6), lowpass(noise(n, 21), 4500, 500)
    ring = [sum(math.sin(2 * math.pi * hz * i / RATE) * fall(i, t) for hz, t in ((412, .05), (663, .04), (1130, .025))) for i in range(n)]
    return [math.tanh(1.6 * math.sin(low[i]) * fall(i, .07) + 1.5 * hiss[i] * fall(i, .03) + .3 * ring[i]) for i in range(n)]


def wander(n, seed, hz):
    """Noise that takes about 1 / hz seconds to change its mind, -1 to 1"""
    r, step = random.Random(seed), RATE / hz
    v = [r.uniform(-1, 1) for _ in range(int(n / step) + 3)]
    out = []
    for i in range(n):
        k, t = int(i / step), i / step % 1
        t = t * t * (3 - 2 * t)
        out.append(v[k] * (1 - t) + v[k + 1] * t)
    return out


def band(x, lo, hi):
    a, b = lowpass(x, hi, hi), lowpass(x, lo, lo)
    return [p - q for p, q in zip(a, b)]


def tyre(n, hz, seed):
    """One tyre letting go: it sticks and slips, at a pitch that won't keep still"""
    slow, quick, loud = wander(n, seed, 9), wander(n, seed + 1, 70), wander(n, seed + 2, 24)
    out, p = [], 0.0
    for i in range(n):
        p += 2 * math.pi * hz * (1 + .055 * slow[i] + .03 * quick[i]) / RATE
        out.append((math.sin(p) + .55 * math.sin(2 * p + .6) + .3 * math.sin(3 * p + 1)) * (.75 + .25 * loud[i]))
    return out


SEAM = int(0.12 * RATE)     # of a loop, where its end melts into its start
TAIL = int(0.13 * RATE)


def loop(secs, make):
    """make(n) as a loop, with no seam; and its tail, for when it stops"""
    n = int(secs * RATE)
    x = make(n + SEAM)
    for i in range(SEAM):
        t = i / SEAM
        x[i] = x[i] * math.sqrt(t) + x[n + i] * math.sqrt(1 - t)
    x = x[:n]
    return x, [v * (1 - i / TAIL) ** 1.5 for i, v in enumerate(x[:TAIL])]


def squeal():
    """Sliding: two tyres, and the rubber coming off them"""
    def make(n):
        rub = band(noise(n, 33), 700, 3200)
        return [a + .8 * b + 1.1 * c for a, b, c in zip(tyre(n, 830, 41), tyre(n, 1010, 51), rub)]
    return loop(1.1, make)


def scrub():
    """Nearly sliding, or braking hard: mostly rubber"""
    def make(n):
        rub, loud = band(noise(n, 35), 450, 1700), wander(n, 36, 30)
        return [.3 * a + 2.2 * b * (1 + .4 * c) for a, b, c in zip(tyre(n, 640, 61), rub, loud)]
    return loop(0.9, make)


def gravel():
    """Off the road: a rumble, and stones under the car"""
    def make(n):
        r, x = random.Random(71), [2.5 * v for v in band(noise(n, 70), 60, 420)]
        for _ in range(int(n / RATE * 95)):
            at, hz, g = r.randrange(n), r.uniform(700, 2600), r.uniform(.2, 1.1)
            for i in range(min(260, n - at)):
                x[at + i] += g * fall(i, .0025) * math.sin(2 * math.pi * hz * i / RATE)
        return x
    return loop(1.0, make)


# In mkpcm.py's order (CMakeLists.txt); each with its loudness. A loop is followed by its tail
PCM = {"crash": (crash, 4600), "thud": (thud, 3000)}
LOOPS = {"gravel": (gravel, 1150), "scrub": (scrub, 750), "squeal": (squeal, 1200)}


def save(path, x):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", round(max(-1, min(1, v)) * 32767)) for v in x))


def main():
    blob, rows = b"", []
    for lane, effects in PSG:
        for fn, target in effects:
            at = []
            for v in matched(fn(), target):
                at.append(len(blob))
                blob += v.stream()
            rows.append((fn.__name__.upper(), lane, at))
    (ROOT / "src/gen").mkdir(exist_ok=True)
    (ROOT / "music" / "sfx.bin").write_bytes(blob)

    for name, (fn, target) in {**PCM, **LOOPS}.items():
        folder = ROOT / "music" / "pcm"
        if (folder / f"{name}.wav").exists() and "--pcm" not in sys.argv:
            continue
        if name in LOOPS:
            x, tail = fn()
            gain = target / loudness(x) / 32767
            save(folder / f"{name}.wav", [v * gain for v in x])
            save(folder / f"{name}_end.wav", [v * gain for v in tail])
            continue
        x = fn()
        n, gain = int(0.05 * RATE), target / loudness(x) / 32767
        save(folder / f"{name}.wav", [v * gain * min(1, (len(x) - i) / n) for i, v in enumerate(x)])  # to silence, without a click

    h = ["/* Generated by tools/gen_sfx.py: do not edit by hand. */", "#ifndef SFX_IDS_H", "#define SFX_IDS_H", "",
         "enum {", "    /* On the PSG */"]
    h += [f"    SFX_{name}," for name, _, _ in rows]
    h += ["    /* Samples, in the order of pcm.bin (CMakeLists.txt) */", "    SFX_PCM,"]
    h += [f"    SFX_{name.upper()}{' = SFX_PCM' if i == 0 else ''}," for i, name in enumerate(PCM)]
    h += ["    /* Loops, each with its tail: quiet to loud */"] + [f"    SFX_{name.upper()}, SFX_{name.upper()}_END," for name in LOOPS]
    h += ["    SFX_COUNT", "};", "", f"#define SFX_BLOB_SIZE {len(blob)}", "", "/* Two PSG voices each */", "enum {"]
    h += [f"    LANE_{lane}," for lane, _ in PSG]
    h += ["    LANE_COUNT", "};", "", "#ifdef SFX_TABLES", "#define SFX_NO_VOICE 0xFFFF", "static const struct {",
          "    uint8_t lane;", "    uint16_t voice[2]; /* offsets in the blob */", "} sfx_table[SFX_PCM] = {"]
    h += [f"    {{LANE_{lane}, {{{at[0]}, {at[1] if len(at) > 1 else 'SFX_NO_VOICE'}}}}}, /* {name} */"
          for name, lane, at in rows]
    h += ["};", "#endif", "", "#endif /* SFX_IDS_H */", ""]
    (ROOT / "src" / "gen" / "sfx_ids.h").write_text("\n".join(h))
    print(f"{len(rows)} PSG effects, {len(blob)} bytes; {len(PCM)} samples, {len(LOOPS)} loops")


if __name__ == "__main__":
    main()
