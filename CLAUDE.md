# 6502 Driver: a perspective driving game for the Picocomputer 6502 (llvm-mos, C and some assembly)

A port of `~/Software/Atari7800/7800Driver`, whose `src/*.asm` and `docs/ENGINE.md` explain the rules and the road. `../RPMegaRacer` is the
model for sound, saves and tests. HANDOFF.md has the current state: keep it up to date.

## Build / test
- `cmake --preset llvm-mos/Release`, then `cmake --build --preset llvm-mos/Release -j8` → `build/llvm-mos/release/RP6502_Driver/`.
- `python3 tests/run.py [names] [--out DIR]`: about 45 seconds. All must pass before a commit. **`STEER`... and `CARS_X` there are byte
  offsets into `player_t` and `cars_t`** (`src/game.h`): change a struct, change them.
- The tests poke `debug_stage` (where a game starts) and `debug_bot` (the car drives itself, not very well).
- **The `.sav` beside the ROM is the player's own scores.** Give every emulator run its own `--save-file`.
- The manual: the text is `docs/manual/manual.html`; `.venv/bin/python tools/make_manual.py` takes its pictures from the built game and prints the PDF (Chrome).
  Change the rules, the controls or the HUD, and change it, README.md and `src/help.txt`.
- A push to `main` publishes the web player. Commit and push only when the user says so.

## The picture
- `road.c` works out, for each line of the screen, which ready-made one-line picture of a road to show, where, and in which palette. Each line has
  a mode 3 of its own (`gfx_mode`), and `send_lines` (`core.s`) sends all of that just after vsync, before the beam gets there. The sprites' lists
  take turns (`gfx_show`).
- The road ends part of the way to a corner (`road_end()`), at a distance that stays the same. At a corner its edge would come nearer and jump back at each one, with
  everything behind it: up to three lines, six in the fog. Tests: `steady`, `duel_steady`; they read `skyline`, as `ground` is counting while `road()` works.
- **Time is short on the split screen**, and one race is too different from the next to measure it: compare the mean of ten seeds, on PINE PASS, NIGHT DRIVE and
  NEON CITY. The last part costs 5% of the pictures there, which ending at `CARSEE` pays for.
- **Change what's on the screen only in `gfx_show`**, or it tears: a gate sets `sky_new` for that.
- The loop in `main.c` waits for a new frame to start before it shows a picture that took longer than one, for two players and at a gate. If something looks cut
  in half and shifted, look there first. A screenshot shows it.
- The gate is `arch()` in `things.c`, built of small pieces from `arch()` in `gen_art.py`. It stands on the first section of each stage's list.
- `sprite()` writes its list through RW0 as it goes. Nothing between `things()` and `us()` may touch RW0.
- One player: a picture every frame, the game stepping every other one, and pictures between drawn half a step on. Two players: 30 a second.
  `pictures` and `late` count; the `rate` tests check.
- The next stage comes in while driving (`load_step`): each piece waits until what it replaces is out of sight. There are two sets of palettes.

- Fog is a stage whose `sight` is under `CLEAR`. It has fades of its own (`FOG_FADE`, `FOG_Z` in `gen_art.py`; `road_haze()` changes over), whole just
  before the road ends, pines for mountains, and banks of mist (`mist()` in `things.c`). There's no see-through on the VGA: mist leaves pixels out.

## Text and banners
- Mode 1 has a font of ours, and **a config and a palette for each line of a character** (`text_program()` in `gfx.c`, `tools/lettering.py`): so a colour index is a
  ramp down the letter, and one that's clear on some lines is a panel's edge. `C_` in `game.h` lists them. A panel needs the row above and the row below for its edges, and there are 16 rows: nothing checks, and a 17th is written over the sky.
- The font has 128 glyphs. The rest of its 2 KB is `font_line_t`: palettes and configs live there.
- Banners are big letters drawn by `lettering.py` into `images/banners.bin`, in the order of `BANNER_` in `game.h`. Two at once, loaded over the title's picture,
  so `gfx_logo(true)` loads that again. A new one: add it to both lists.

## Sound: three devices at once
- **OPL2: all music**, nine channels, streamed (`music.c`). Tunes are text in `tools/songs.py`; `gen_music.py` arranges them, `mkopl.py` packs them at build.
  `tools/hear_music.py` measures the mix. An instrument that's changed must be measured again (`--measure`).
- **The music comes first**: the engine is about 7 dB under it in the midrange, and the tyres level with it. Compare with `wav` recordings, by band: an engine that's
  all bass measures loud and can't be heard on small speakers.
- **PSG**: channels 0-3 are held notes (`engine.c`): exhaust pulses, a throb an octave under, noise gated to bursts at the firing rate, and the nearest car;
  for two players, pulses and noise for each. 4-7 are effects (`sfx.c`).
  **A held note only sounds at levels no louder than its attack level.** With a silent attack it's silent for good, and nothing says so. Test: `engine`.
- **PCM**: one sample at a time (`sfx.c`). The tyres are loops, `sfx_loop()`, under the crash and the thud. Each loop has a tail, `_END`, for when it stops.
  `drive()` sets `me.tyres`; `tyres()` plays the louder player's. Test: `tyres`.
- `python3 tools/gen_sfx.py` keeps the WAVs that are there, as they may have been edited; `--pcm` makes them all again. A new sample goes in CMakeLists.txt too, in order.
- To hear a run: `wav "f.wav" FRAMES` in a script, without `--mute`.

## Memory
- XRAM is one struct, `src/xram.h`, and nearly full. The OPL2's registers must start a page, and so must each stage's palettes.
- `-Oz`: `-O2` inlines more than fits. `core.s` has 20 bytes of zero page: more there, and `-mreserve-zp` in CMakeLists.txt must follow.
- `tools/gen_art.py` writes `src/gen/assets.h`, and sizes in `stage_t` and `stage_pal_t` must match it.

## One player's clock
- A game starts with 72 s. From stage 7 a gate gives a second less at every other gate (`J_GATE` in `track.c`), and NORMAL's give one less again, from the first gate on.
  **The user wants a messy run to end in the first round, and nobody to get round NORMAL on a first or second try.** `extra` in `tools/stages.py` (run `gen_art.py` after a change,
  the build doesn't) makes NORMAL's gates 2 to 3 s less than `debug_bot` 5 takes, come into at speed: 61, 65, 64, 64, 66.5 and 68.5 s, and 67.5 for the first from a standstill. The user,
  with a crash or so, is about as quick, and on this clock got to stage 7 on NORMAL, and nearly round HARD at the fourth try. **The user is happy with both: leave them.** Once it was 8 less for each round, which stopped everybody in stage 7 or 8, good or
  not. A stage takes as long in later rounds as in the first: the traffic hardly matters, so **the clock is the difficulty**. Tests: `ramp`.
- `hard` is HARD: `round_` starts at 1, and the stage number leaves that out. Scores: `saved[hard]`; the file is two of 1.0's, so 1.0 reads the first. Test: `hard`.
- `debug_bot` 4 and 5 drive one player's car as the computer does on NORMAL and HARD, to time whole games.

## Two players
- `me` is whoever's turn it is, and `swap_me()` changes over. `cars.ahead` is always from `me`, so it shifts them all; `swap_only()` doesn't, for code
  that doesn't look at the cars. A test that reads between two frames may catch it halfway: see `duel_share`.
- They share the traffic: `traffic_two()` moves it once a step, then `traffic()` is each player's own part. The other car is after it, at `car_hi`.
  There are as many ahead of the leader as one player has. What they pass is there for the one behind, who gets some of their own when `FAR_AHEAD` back.
  `past` means not on the road. **A car may come or go only where neither can see it.** Test: `duel_share`.
- A car from behind goes round a player or waits, `go_round()`. Cars nobody sees come slowly nearer, or the road empties after a crash. Test of the first: `duel_behind`.
- `int` has 16 bits: `-0x8000` is +32768. Write distances with `SEGS()`.
- The road's memory is 256 segments, so nobody may be more than `LEAD` ahead.
- `versus`: the computer drives the second car, and player 1 has all the keys. Otherwise both must press A before a race.
- **The computer drives by the players' rules, as the user insists**: `ai()` only turns the wheel and works the pedals, and `drive()` does the rest, with the same grip,
  skids, shoulder and scenery. It stays between the kerbs.
- Its levels are `skills[]` in `two.c`, tuned by the time of a race, not by bumps (the user's choice). On an empty road the rules allow 58, 63, 63, 60, 65 and 73 s,
  road by road. Alone in traffic HARD takes 65, 68, 66, 66, 69 and 72, NORMAL 69, 74, 71, 68, 73 and 74. The user's clean runs: 70, 72, 66-68, 70, 70 and 72, and NORMAL
  is to be about 2 s behind those. On HARD the user / the computer: 66.2/65.5, 69.8/69.5, 70.1/70.7, 71.5/68.2, 68.9/67.0, 72.9/69.5. **The user
  is happy with both levels: leave them.** In NEON CITY both take bends faster (`care`), as people do. The `duel_` test of each level times one road, with `debug_bot` 2:
  a lead of 200 doesn't end it then. Change how it drives, or the traffic, and time them all again.
- `me.time` is a player's own time, in steps, once they're home. The race goes on for the other (`after`), until they're home too or the winner presses A.
- On EASY it eases off when it leads, to about the speed of traffic, which then stays ahead out of its sight: `traffic_two()` slows down those neither can see. Test: `duel_city`.
