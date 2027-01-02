#!/usr/bin/env python3
"""Runs the tests in the emulator, six at a time: well under a minute.

  tests/run.py              everything
  tests/run.py gate pads    some; --list names them
  tests/run.py --out DIR    keeps the screenshots there

A test writes an emulator script with a Game's help; `wait` and `peek` in it check as it goes. What it dumps is checked after."""

import argparse
import array
import re
import subprocess
import sys
import tempfile
import time
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build/llvm-mos/release/RP6502_Driver"
ROM, EMU = BUILD / "RP6502_Driver.rp6502", BUILD / "rp6502-emu"

TITLE, COUNT, RACE, OVER, ENTRY, PAUSE, WAIT, READY, DUEL, HOME = range(10)  # src/game.h
# Offsets in player_t
STEER, SPEED, POS, PX, CRASH, HURT, OFFR, SKID, TIME = 0, 1, 3, 7, 17, 18, 20, 21, 27
NCAR = 17
CARS_X = 6 * NCAR  # in cars_t; and then where to


class Game:
    def __init__(self, out, name):
        self.out, self.name, self.s, self.keys, self.heard = Path(out), name, ["seed 3"], [], False

    def __call__(self, *lines):
        self.s += lines
        return self

    def tap(self, key="space", then=6):
        return self(f"press {key}", "run 4", f"release {key}", f"run {then}")

    def state(self, n, frames=600):
        return self(f"wait state {n} {frames}")

    def race(self, stage=0, bot=1):
        return self("run 130", f"poke debug_stage {stage}", f"poke debug_bot {bot}").tap().state(COUNT, 60).state(RACE)

    def duel(self, *joins):
        """The two players' wait, then a race: with one gas to press, it's against the computer"""
        self.wait(len(joins))
        for k in joins:
            self(f"press {k}", "run 4")
        self.state(READY, 60).state(DUEL)
        for k in joins:
            self(f"release {k}")
        return self

    def wait(self, players, stage=0):
        self("run 130", f"poke debug_stage {stage}")
        for _ in range(players):
            self.tap("right")
        return self.tap().state(WAIT, 60)("run 40")

    def get(self, key, what, n=1):
        """what's n bytes are result[key] afterwards, as a number"""
        self.keys.append(key)
        return self(f"dump {what} {n}")

    def shot(self, name):
        return self(f'shot "{self.out}/{self.name}-{name}.png"')

    def wav(self, name, frames):
        self.heard = True
        return self(f'wav "{self.out}/{self.name}-{name}.wav" {frames}')

    def rms(self, name):
        """Of what was recorded, 1 being full scale"""
        with wave.open(str(self.out / f"{self.name}-{name}.wav")) as w:
            a = array.array("h", w.readframes(w.getnframes()))
        mean = sum(a) / len(a)
        return (sum((v - mean) ** 2 for v in a) / len(a)) ** .5 / 32768

    def run(self, save=None):
        path = self.out / f"{self.name}.txt"
        path.write_text("\n".join(self.s) + "\n")
        r = subprocess.run([EMU, ROM, *([] if self.heard else ["--mute"]), "--script", path, "--save-file", save or self.out / f"{self.name}.sav"],
                           capture_output=True, text=True, timeout=100)
        assert r.returncode == 0, (r.stderr or r.stdout).strip()
        rows = [l for l in r.stdout.splitlines() if re.fullmatch(r"([0-9A-F]{2} ?)+", l.strip())]
        assert len(rows) == len(self.keys), r.stdout
        self.s, keys, self.keys = ["seed 3"], self.keys, []
        return {k: int.from_bytes(bytes.fromhex(v), "little") for k, v in zip(keys, rows)}


def signed(v, n):
    return v - (1 << 8 * n) if v >> (8 * n - 1) else v


def autop(r):
    """Which of the two drive themselves. me is whoever's turn it was"""
    return (r["other"], r["me"]) if r["who"] else (r["me"], r["other"])


def title(g):
    """The title drives by itself, and shows the scores in turn"""
    r = g("run 200").shot("menu")("run 420").shot("scores").get("pos", f"me+{POS}", 4).run()
    assert r["pos"] > 20 << 16


def rate(stage):
    def test(g):
        """20 seconds of a stage at 60 pictures a second"""
        g.race(stage)("run 60").get("a", "pictures", 2)("run 1200").shot("race").get("b", "pictures", 2).get("late", "late", 2)
        r = g.run()
        assert r["b"] - r["a"] >= 1180, f"{r['b'] - r['a']} pictures in 1200 frames"
        assert r["late"] <= 1, f"{r['late']} late pictures"
    return test


def gate(stage):
    def test(g):
        """To a gate and through it: the next stage, more time and points, and no slow picture"""
        g.race(stage)
        for _ in range(2):
            g("poke timer 99", "run 1500")
        g("poke timer 99", f"wait stage {(stage + 1) % 6} 4000").get("round", "round_").get("timer", "timer").shot("gate")
        r = g("run 300").shot("after").get("late", "late", 2).get("hills", "hill_dn").run()
        assert r["round"] == (stage == 5) and r["timer"] > 60 and r["late"] <= 1, r
        assert r["hills"] == 0, r
    return test


def ramp(stage, round_, less, level=0):
    def test(g):
        """What the next gate gives: that much less than in tools/stages.py"""
        extra = [62, 63, 63, 63, 64, 66][(stage + 1) % 6]      # tools/stages.py
        g.race(stage, 5)(f"poke round_ {round_}", f"poke hard {level}")
        for _ in range(2):
            g("poke timer 99", "run 1500")
        n = 1000
        for i in range(n):
            if i % 300 == 0:
                g("poke timer 29")
            g("run 2").get(f"s{i}", "stage").get(f"t{i}", "timer").get(f"u{i}", "tsub")
        r = g.run()
        i = next((i for i in range(1, n) if r[f"s{i}"] != r["s0"]), 0)
        assert i, "no gate"
        gave = r[f"t{i}"] - r[f"t{i - 1}"] + (r[f"u{i}"] > r[f"u{i - 1}"])     # (a second may have gone by in the same step)
        assert gave == extra - less, f"{gave}, not {extra - less}"
    return test


def steady(stage, two=False):
    def test(g):
        """What's behind the road holds still: only the road's own hills move it, a line at a time, and it doesn't shake"""
        g.wait(1, stage)("poke debug_bot 2").tap().state(READY, 60).state(DUEL) if two else g.race(stage, 5)
        g("run 200")
        n, half = 1000, 1 + two
        for i in range(n):
            g("run 2").get(f"y{i}", "skyline", 2)
        r = g.shot("view").run()
        for k in range(half):
            y = [r[f"y{i}"] >> 8 * k & 255 for i in range(n)]
            d = [(i, b - a) for i, (a, b) in enumerate(zip(y, y[1:])) if a != b]
            shakes = sum((a > 0) != (b > 0) and j - i <= 15 for (i, a), (j, b) in zip(d, d[1:]))
            assert all(abs(a) < 2 for i, a in d) and shakes < 20, (k, shakes, [v for v in d if abs(v[1]) > 1][:9])
    return test


def crash(g):
    """Off the road into a tree, and back on it from a standstill"""
    g.race(bot=0)("press space", "run 260", "press right", f"wait me+{CRASH} 190 900", "run 4").shot("boom")
    r = g(f"wait me+{CRASH} 0 250").get("px", f"me+{PX}", 4).get("v", f"me+{SPEED}", 2).run()
    assert 40 < signed(r["px"], 4) / 256 < 60 and r["v"] < 2000, r


def bump(g):
    """Into the back of a car: half its speed, and it's pushed on"""
    g.race(bot=0)("press space", "run 240", f"poke cars+{CARS_X} 0", f"poke cars+{CARS_X + NCAR} 0", "poke cars 0 0 1 0")
    g(f"wait me+{HURT} 23 60").get("v", f"me+{SPEED}", 2).shot("bump")
    assert g.run()["v"] >> 8 < 20


def pause(g):
    g.race()("run 100").tap("p").state(PAUSE, 10).get("a", f"me+{POS}", 4)("run 60").shot("paused").get("b", f"me+{POS}", 4)
    g.tap("p").state(RACE, 10)("run 60").get("c", f"me+{POS}", 4).tap("p").tap("down").tap("enter").state(TITLE, 60)
    r = g.run()
    assert r["a"] == r["b"] < r["c"], r


def press(g, *buttons, pad=0):
    for b in buttons:
        g(f"pad {pad} press {b}", "run 4", f"pad {pad} release {b}", "run 8")
    return g


def leave(g):
    """The pause's menu, and QUIT on the title, with a gamepad and then with the keys. B only points at QUIT, and View does nothing"""
    g("pad 0 connect western").race()("run 60")
    press(g, "select").get("view", "state")
    press(g, "start").state(PAUSE, 10).shot("paused")
    press(g, "b").get("b", "state")
    press(g, "start").state(PAUSE, 10)
    press(g, "down", "start").get("start", "state")     # Start goes on, whatever is chosen
    press(g, "start", "down").shot("chosen")
    press(g, "a").state(TITLE, 60)("run 60")
    press(g, "b").shot("alone").get("alone", "menu")("poke menus 4")              # As if a launcher had started it: without one there's no QUIT
    press(g, "b", "b").shot("quit").get("title", "state")
    press(g, "a")("run 30", "expect exit 0")
    assert g.run() == dict(view=RACE, b=RACE, start=RACE, title=TITLE, alone=0)
    for key in ("enter", "escape"):                     # held: it pauses once, and goes on once
        g.race()("run 60", f"press {key}", "run 30").state(PAUSE, 1)(f"release {key}", "run 8", f"press {key}", "run 30").state(RACE, 1).run()
    g.race()("run 60").tap("escape").state(PAUSE, 10).tap("escape").state(RACE, 10)("run 30").tap("escape").tap("down").tap("enter").state(TITLE, 60)
    g("run 60", "poke menus 4").tap("escape").tap("enter")("run 30", "expect exit 0").run()


def scores(g):
    """Time runs out; a high score's name is entered, and is there the next time"""
    g.race(bot=0)("poke score 64 31", "poke timer 1").state(OVER, 80).state(ENTRY, 300)("run 40").tap("up")("run 20")
    g.tap(then=20).tap(then=20).shot("entry").tap().state(TITLE, 60).get("top", "saved+2", 2)
    save = g.out / "scores.sav"
    save.unlink(missing_ok=True)        # --out keeps the last run's
    assert g.run(save)["top"] == 8000
    assert g("run 60").get("top", "saved+2", 2).get("second", "saved+4", 2).run(save) == dict(top=8000, second=5000)


def clock(g):
    """What a game starts with, on NORMAL and on HARD: tools/stages.py's, once gen_art.py has run"""
    for keys in ((), ("up",)):
        g("run 130")
        for k in keys:
            g.tap(k)
        r = g.tap().state(COUNT, 60).get("timer", "timer").get("hard", "hard").run()
        assert r == dict(timer=72, hard=len(keys)), r


def hard(g):
    """One player's HARD: the second round's traffic and gates from the start, and scores of its own"""
    g("run 130").tap("up").get("table", "hard").shot("title").tap().state(COUNT, 60).state(RACE).get("round", "round_").get("cars", "car_hi").shot("race")
    g("poke score 64 31", "poke timer 1").state(OVER, 80).state(ENTRY, 300)("run 40").tap(then=20).tap(then=20).tap().state(TITLE, 60)
    save = g.out / "hard.sav"
    save.unlink(missing_ok=True)
    assert g.run(save) == dict(table=1, round=1, cars=8)
    assert g("run 60").get("normal", "saved+2", 2).get("hard", "saved+35", 2).get("next", "saved+37", 2).run(save) == dict(normal=5000, hard=8000, next=5000)


def pads(g):
    """A gamepad's stick is in proportion, its trigger is the gas, and B the brake"""
    g("pad 0 connect western sticks", "run 130", "pad 0 press a", "run 4", "pad 0 release a").state(RACE)
    g("pad 0 press a", "run 120").get("v", f"me+{SPEED}", 2)
    g("pad 0 stick 60 0 0 0", "run 20").get("part", "me").get("px", f"me+{PX}", 4)
    g("pad 0 stick -127 0 0 0", "run 30").get("full", "me")("pad 0 release a", "pad 0 press b", "run 60").get("slow", f"me+{SPEED}", 2)
    r = g.run()
    assert r["v"] > 20 << 8 and 5 < r["part"] < 40 and signed(r["px"], 4) > 0 and signed(r["full"], 1) < -55 and r["slow"] < r["v"] - 2560, r


def duel_ai(g):
    """Alone in a race for two: the computer drives the other car, and gets to the gate"""
    g.duel("space").get("who", "who").get("me", "me+22").get("other", "other+22").shot("start")("run 60").get("a", "pictures", 2)
    g("run 1200").get("b", "pictures", 2).shot("race").state(HOME, 5000).get("wins", "wins", 2).shot("home")
    r = g.run()
    assert autop(r) == (0, 1), r
    assert r["b"] - r["a"] >= 580, f"{r['b'] - r['a']} pictures in 1200 frames"
    assert r["wins"] == 256, r


def duel_two(g):
    """Two people, on the keyboard; the first to be 200 segments ahead wins, and twice is the match"""
    g.duel("space", "enter").get("who", "who").get("me", "me+22").get("other", "other+22")
    g("press space", "run 300").shot("ahead")
    g("run 1200").state(HOME, 3000).get("one", "wins", 2)("release space", "run 150").tap().state(WAIT, 60).shot("next")
    r = g.run()
    assert autop(r) == (0, 0) and r["one"] == 1, r


def engine(g):
    """The engine is heard on the line, where there's no music; and nothing is when the game's paused"""
    g("run 130").tap(then=60)("press space", "run 36").wav("line", 20).state(RACE)("run 60").tap("p")("run 30").wav("paused", 20)
    g.run()
    assert g.rms("line") > .01 and g.rms("paused") < .001, (g.rms("line"), g.rms("paused"))


def tyres(g):
    """Wheelspin, braking, gravel and a slide each have their loop, and stop"""
    ids = {n: i for i, n in enumerate(x for x in re.sub(r"/\*.*?\*/", "", (ROOT / "src/gen/sfx_ids.h").read_text(), flags=re.S)
                                      .split("enum {")[1].split("}")[0].replace(" = SFX_PCM", "=").replace("\n", "").replace(" ", "").split(",") if x != "SFX_PCM")}
    ids = {k.rstrip("="): v for k, v in ids.items()}
    g.race(1, bot=0)("press space", f"wait me+{SPEED + 1} 4 60").get("spin", "loop")("run 200").get("none", "loop")
    g("release space", "press s", "run 10").get("brake", "loop")("release s", "press space", "run 90", "press right", f"wait me+{OFFR} 1 400", "run 4")
    g.get("off", "loop")("release right", "press left", f"wait me+{OFFR} 0 400", "release left", f"wait me+{SKID} 1 1500", "run 4").get("slide", "loop")
    r = g.wav("slide", 20).run()
    assert r == dict(spin=ids["SFX_SQUEAL"], none=0, brake=ids["SFX_SCRUB"], off=ids["SFX_GRAVEL"], slide=ids["SFX_SQUEAL"]), (r, ids)


def duel_fog(g):
    """The fog on two screens, still 30 pictures a second"""
    g.wait(1, 3)("press space").state(READY, 60).state(DUEL)("run 60")
    r = g.get("a", "pictures", 2)("run 1200").get("b", "pictures", 2).shot("race").run()
    assert r["b"] - r["a"] >= 580, f"{r['b'] - r['a']} pictures in 1200 frames"


def look(g, i):
    """The road for two, for seen()"""
    g.get(f"who{i}", "who").get(f"me{i}", f"me+{POS}", 4).get(f"other{i}", f"other+{POS}", 4).get(f"cars{i}", "cars", 4 * NCAR).get(f"off{i}", f"cars+{9 * NCAR}", NCAR)


def seen(r, i, n):
    """How far the first player's ahead of the second, and each one's distances to the n cars that may be on the road, or None"""
    me, other = r[f"me{i}"], r[f"other{i}"]
    d = [signed(r[f"cars{i}"] >> 32 * k & 0xFFFFFFFF, 4) for k in range(n)]
    off = [r[f"off{i}"] >> 8 * k & 255 for k in range(n)]
    mine = [None if o else v / 65536 for v, o in zip(d, off)]
    theirs = [None if o else (v + me - other) / 65536 for v, o in zip(d, off)]
    p = (theirs, mine) if r[f"who{i}"] else (mine, theirs)
    return (other - me if r[f"who{i}"] else me - other) / 65536, *p


def ahead(cars):
    return sum(c is not None and 0 <= c < 14 for c in cars)


def duel_city(g):
    """The most traffic on two screens, still 30 pictures a second; and while player 1 stands still, the computer always has some in sight.
    EASY waits, at the traffic's own speed"""
    g.wait(1, 5).tap("s").tap().state(READY, 60).state(DUEL)("run 400").get("a", "pictures", 2)
    for i in range(20):
        g("run 57")
        look(g, i)
        g(f"run {1 + i % 3}")       # twice, as one may be read while swap_me() is at work
        look(g, 100 + i)
    r = g.get("b", "pictures", 2).shot("race").run()
    n = [max(ahead(seen(r, k, 16)[2]) for k in (i, 100 + i)) for i in range(20)]
    assert min(n) >= 1 and sum(n) >= 60, n
    assert r["b"] - r["a"] >= 565, f"{r['b'] - r['a']} pictures in 1179 frames"


def times(r):
    """Each one's, in seconds"""
    return tuple(v / 30 for v in ((r["other"], r["me"]) if r["who"] else (r["me"], r["other"])))


def duel_behind(g):
    """A car that comes from behind waits, if there's no lane free of a player who's standing still, and isn't driven through them"""
    # player 1 goes a little way and stops, at -36, between two lanes; player 2 is still at the start, so what's between the two stays
    g.wait(2, 0).tap("space").tap("enter").state(READY, 60).state(DUEL)("press space", "run 200", "release space", "run 260")
    # the first car: a segment behind, in the lane on the left, at 27. More than once, as view() puts back where they were
    for _ in range(5):
        g("poke cars 0 0 255 255", f"poke cars+{4 * NCAR} 0 27", f"poke cars+{CARS_X} 194", f"poke cars+{CARS_X + NCAR} 194", f"poke cars+{9 * NCAR} 0", "run 1")
    for i in range(30):
        g("run 5")
        look(g, i)
        g.get(f"x{i}", f"cars+{CARS_X}")
    r = g.run()
    d = [(seen(r, i, 12)[1][0], signed(r[f"x{i}"], 1)) for i in range(30)]
    d = [(a, x) for a, x in d if a is not None and abs(a) < 3]      # (the rest are read while the players change over)
    assert len(d) > 15 and all(a < 0 for a, x in d), d


def level(which, least, most):
    def test(g):
        """The computer alone on RED MESA, where nobody can do better than 62 seconds: how long it takes at this level"""
        g.wait(1, 1)
        for _ in range(which):
            g.tap("w")
        g.shot("choice")("poke debug_bot 2").get("level", "level").tap().state(READY, 60).state(DUEL)
        r = g.state(HOME, 6000).get("who", "who").get("me", f"me+{TIME}", 2).get("other", f"other+{TIME}", 2).run()
        assert r["level"] == (1 + which) % 3 and least <= times(r)[1] <= most, (r, times(r))
    return test


def duel_time(g):
    """The tests' driver against the computer: the first home wins, and the other drives on for a time of their own"""
    g.wait(1, 0)("poke debug_bot 1").tap().state(READY, 60).state(DUEL)("run 1200").shot("race")
    g("wait after 4 5000").get("early", "state").shot("first").state(HOME, 2000)("run 140").shot("both")
    r = g.get("who", "who").get("me", f"me+{TIME}", 2).get("other", f"other+{TIME}", 2).get("wins", "wins", 2).run()
    a, b = times(r)
    assert r["early"] == DUEL and a > 50 and b > 50 and r["wins"] == (1 if a < b else 256), (r, a, b)


def duel_share(g):
    """The traffic is the same for both, whether they're side by side, one stops, or catches up; it comes and goes out of their sight"""
    g.wait(2, 1).tap("space").tap("enter").state(READY, 60)("press space", "press enter").state(DUEL)
    steps = 0
    for what, n in (("run 0", 60), ("release space", 70), ("press space", 60), ("release enter", 110)):
        g(what)
        for _ in range(n):
            g("run 4")
            look(g, steps)
            g.get(f"v{steps}", f"me+{SPEED + 1}").get(f"w{steps}", f"other+{SPEED + 1}")
            steps += 1
        g.shot(what.replace(" ", "-"))
    r = g.run()
    last, bad, gaps, few = None, [], [], 0
    for i in range(steps):
        gap, *both = seen(r, i, 12)
        gaps.append(gap)
        for p in range(2):
            for k in range(12):
                if not last:
                    continue
                was, now = last[p][k], both[p][k]
                if now is None:
                    if was is not None and 0 <= was < 13:
                        bad.append((i, p, k, was, now))
                    continue
                # It may be read while swap_me() is at work, and some cars are the other player's still: off by the gap
                may = [now, now + gap, now - gap]
                if was is None:
                    if all(0 <= v < 13 for v in may):
                        bad.append((i, p, k, was, now))
                    continue
                if abs(now - was) > 2.2:
                    now = both[p][k] = min(may, key=lambda v: abs(v - was))
                if (0 <= was < 13 or 0 <= now < 13) and abs(now - was) > 2.2:
                    # is it still there the next time? If not, it was the reading: the players' places change over a byte at a time
                    then = seen(r, i + 1, 12)[1 + p][k] if i + 1 < steps else None
                    if then is not None and abs(then - was) < 3:
                        both[p][k] = was
                    else:
                        bad.append((i, p, k, was, now))
        v = (r[f"w{i}"], r[f"v{i}"]) if r[f"who{i}"] else (r[f"v{i}"], r[f"w{i}"])
        few += any(s >= 34 and ahead(p) == 0 for s, p in zip(v, both))   # from a slow one, traffic drives away
        last = both
    assert not bad, bad[:5]
    assert max(gaps) > 5 and min(gaps) < -20, (min(gaps), max(gaps))
    assert few < steps / 50, f"nobody ahead {few} of {steps} times"


def duel_back(g):
    """The title from everywhere in a race for two, with the pads; there's music while they wait, and both must be ready"""
    g("pad 0 connect western", "pad 1 connect western")
    go = lambda p, b, then=8: g(f"pad {p} press {b}", "run 4", f"pad {p} release {b}", f"run {then}")
    g.wait(2).wav("wait", 60).shot("wait")
    go(1, "b").state(TITLE, 60)("run 60")
    go(0, "a").state(WAIT, 60)("run 40")
    go(0, "a", 60).get("one", "state").shot("one")
    go(1, "a").state(READY, 60).state(DUEL)("run 60")
    go(1, "start").state(PAUSE, 10).shot("paused")
    go(1, "down"), go(1, "a").state(TITLE, 60)("run 60")
    go(0, "a").state(WAIT, 60)("run 40")
    go(0, "a"), go(1, "a").state(READY, 60).state(DUEL)("pad 0 press a").state(HOME, 3000)("pad 0 release a", "run 200").shot("home")
    go(0, "b").state(TITLE, 60).get("two", "two")
    r = g.run()
    assert r == dict(one=WAIT, two=0), r
    assert g.rms("wait") > .01, g.rms("wait")


TESTS = dict(title=title, engine=engine, tyres=tyres, duel_fog=duel_fog, duel_city=duel_city, duel_back=duel_back, duel_share=duel_share, duel_time=duel_time, duel_behind=duel_behind, duel_normal=level(0, 70, 82), duel_hard=level(1, 62, 73), duel_easy=level(2, 77, 110), crash=crash, bump=bump, pause=pause, leave=leave, scores=scores, hard=hard, clock=clock, pads=pads, duel_ai=duel_ai, duel_two=duel_two,
             **{f"rate{i + 1}": rate(i) for i in range(6)}, **{f"gate{i + 1}": gate(i) for i in range(6)}, **{f"steady{i + 1}": steady(i) for i in range(6)},
             **{f"duel_steady{i + 1}": steady(i, True) for i in range(6)},
             ramp2=ramp(0, 0, 1), ramp7=ramp(5, 0, 2), ramp9=ramp(1, 1, 3), ramp13=ramp(5, 1, 5), ramp_hard=ramp(0, 1, 1, 1))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("names", nargs="*", help="tests, or the start of their names")
    p.add_argument("--out")
    p.add_argument("--list", action="store_true")
    a = p.parse_args()
    names = [n for n in TESTS if not a.names or any(n.startswith(x) for x in a.names)]
    if a.list or not names:
        sys.exit("\n".join(TESTS))
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(a.out or tmp).resolve()
        out.mkdir(parents=True, exist_ok=True)

        def one(name):
            t = time.time()
            try:
                TESTS[name](Game(out, name))
                bad = None
            except (AssertionError, subprocess.TimeoutExpired) as e:
                bad = str(e) or "failed"
            print(f"{'FAIL' if bad else 'ok  '} {name} {time.time() - t:.1f}s{': ' + bad if bad else ''}", flush=True)
            return bad

        with ThreadPoolExecutor(6) as pool:
            failed = sum(map(bool, pool.map(one, names)))
    print(f"{len(names) - failed} of {len(names)} passed")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
