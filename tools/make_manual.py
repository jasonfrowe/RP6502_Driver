#!/usr/bin/env python3
"""Makes the manual's pictures and its PDF, docs/manual/, and README.md's screenshots/.

  .venv/bin/python tools/make_manual.py          the pictures, from the game as built, and the PDF
  .venv/bin/python tools/make_manual.py --pdf    only the PDF, after a change to manual.html

Needs numpy and Pillow, and Google Chrome to print the PDF. The text is docs/manual/manual.html.
"""

import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tests"), str(ROOT / "tools")]
import gen_art as art  # noqa: E402
from run import CRASH, DUEL, ENTRY, HOME, OVER, PAUSE, READY, SKID, WAIT, Game  # noqa: E402

MAN = ROOT / "docs/manual"
IMG = MAN / "img"
PDF = MAN / "6502_Driver_Manual_5x7.pdf"
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"


def title(g):
    g("run 200").shot("title")("run 420").shot("scores")


def count(g):
    g("run 130").tap(then=95).shot("count")


def crash(g):
    g.race(bot=0)("press space", "run 260", "press right", f"wait me+{CRASH} 190 900", "run 8").shot("crash")


def skid(g):
    g.race(1, bot=0)("press space", f"wait me+{SKID} 1 1500", "run 10").shot("skid")


def entry(g):
    g.race(bot=0)("poke score 64 31", "poke timer 1").state(OVER, 80).state(ENTRY, 300)("run 40").tap("up")("run 20").tap(then=20).shot("entry")


def pause(g):
    g.race(4)("run 500").tap("p").state(PAUSE, 10)("run 30").shot("pause")


def gate(g):
    g.race(1)("poke timer 99", "run 1500", "poke timer 99", "run 1500", "poke timer 50", "wait hill_dn 1 4000", "run 84").shot("gate")


def two(g):
    g("run 130").tap("down").tap().state(WAIT, 60)("run 60").shot("wait")
    g("press space", "run 4", "press enter").state(READY, 60).state(DUEL)("run 110").shot("two")


def win(g):
    g("run 130", "poke debug_stage 5").tap("down").tap().state(WAIT, 60)("run 40", "press space").state(READY, 60).state(DUEL).state(HOME, 5000)("run 50").shot("home")


def stage(n, frames):
    return lambda g: g.race(n - 1)(f"run {frames}").shot(f"race{n}")


SHOTS = dict(title=title, count=count, crash=crash, skid=skid, entry=entry, pause=pause, gate=gate, two=two, win=win,
             **{f"stage{n}": stage(n, f) for n, f in ((1, 1120), (2, 960), (3, 700), (4, 480), (5, 640), (6, 996))})


def cut(name, rgb, on):
    Image.fromarray(np.dstack([rgb, on * 255]).clip(0, 255).astype(np.uint8)).save(IMG / f"{name}.png", optimize=True)


def pictures():
    IMG.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        with ThreadPoolExecutor(5) as pool:
            def one(name):
                g = Game(tmp, name)
                SHOTS[name](g)
                g.run()
            list(pool.map(one, SHOTS))
        for f in sorted(Path(tmp).glob("*.png")):
            Image.open(f).convert("RGB").save(IMG / (f.stem.split("-", 1)[1] + ".png"), optimize=True)
    Image.open(IMG / "race2.png").crop((0, 0, 320, 28)).save(IMG / "hud.png", optimize=True)
    for to, f in dict(title="title", coast="race1", mesa="race2", **{"pass": "race3"}, fog="race4", neon="race6", two="two").items():
        shot = Image.open(IMG / f"{f}.png").resize((640, 480), Image.NEAREST).quantize(256)
        shot.save(ROOT / f"screenshots/{to}.png", optimize=True)
    # The cars, and what's beside the road
    day = {p: art.colouring(p, 0) for p in ("red", "blue", "yellow")}
    cut("car_you", *art.player(0, day["red"]).sample(76, 28.5))
    cut("car_blue", *art.sizes("car", art.car(day["blue"]))[2])
    cut("car_yellow", *art.sizes("car", art.car(day["yellow"]))[2])
    cut("truck", *art.sizes("truck", art.truck(day["blue"]))[2])
    for nm in ("palm", "bush"):
        f, wide = art.SCENERY[nm]
        cut(nm, *art.sizes(nm, f(), wide)[2])
    cut("sign", *art.sizes("chevron", art.chevron(art.SIGN))[2])
    logo = art.logo()[2]
    on = (np.abs(logo - art.rgb("6e786e")).sum(-1) > 1)
    y, x = np.where(on)
    cut("logo", logo[y.min():y.max() + 1, x.min():x.max() + 1], on[y.min():y.max() + 1, x.min():x.max() + 1])


def pdf():
    subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--virtual-time-budget=4000",
                    f"--print-to-pdf={PDF}", (MAN / "manual.html").as_uri()], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print(f"{PDF.relative_to(ROOT)}: {PDF.stat().st_size:,} bytes")


if __name__ == "__main__":
    if "--pdf" not in sys.argv:
        pictures()
    if (MAN / "manual.html").exists():
        pdf()
