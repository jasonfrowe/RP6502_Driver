# Handoff: 2026-12-25

## State
- Playable from end to end: six stages for one player, a race against the computer or a friend, high scores. SDK 0.46. The user says it plays well on real hardware.
- On `main`. A push there publishes the web player: https://jasonfrowe.github.io/RP6502_Driver/RP6502_Driver/
- A 12-page manual in `docs/manual/`, made by `tools/make_manual.py`.
- `tests/run.py`: 25, all passing. 60 pictures a second for one player, 30 for two, with two late pictures a race.
- Room: about 12 KB of RAM, 175 bytes of XRAM.
- README.md says what's in the game, CLAUDE.md how it's put together.

## Since the first version
The user played it, called it a good start, and asked for these:
- **Sound**: tyres squeal, scrub and spin, gravel, a thud, the kerb, wind, and passing cars that pan and drop in pitch.
  The first version's engine and tyres were silent all along (see below).
- **The fog**: a haze that's whole where the road ends, a sky from slate to pale, a veiled sun, pines in the mist, and drifting banks.
- **The music**: bridges, arpeggios, counter-melodies and stabs, so that all nine channels play. Pine Pass and Foggy Moor have tunes of their own.

Then, after playing that ("this is good"):
- **The balance**: the music is 4.5 dB up, and the car well under it. The engine is a new one, of exhaust pulses.
- **The HUD**: leaning panels, a font with shaded letters, big speed and clock, a rev meter, and banners that slide in, instead of plain text.

Then the graphics: neon signs for Neon City's little buildings, a car that turns in perspective (`turned()` in `gen_art.py`, angles in `TURNS`),
and better lamps and lanterns. The gate is an arch over the road, for two players too, who had
no gate before. Two players' pictures no longer tear. Offered next: more kinds of traffic (which need XRAM).

Then, after playing on hardware, the race for two: VS COMPUTER on the title, B back to the title from choosing a road and after a race, a road's tune
while choosing it, and one player's amount of traffic (it was five cars each on every road, and the computer could run out of them).

## The user has decided
- The soundtrack is to stand out over the car, but the engine is to be heard.
- One ROM with a menu is preferred to one for each mode.
- The paddles become a modern gamepad.
- Use the OPL2, the PSG and PCM together, and graphics beyond the 7800's.

## To check by playing
Nobody has judged these by ear or hand; the numbers are where to turn them.
- **Loudness**: tyres against engine against music. `LOOPS` in `tools/gen_sfx.py`, `level()` calls in `src/engine.c`, `MASTER` in `tools/gen_music.py`.
- **The squeal**: does it sound like rubber? `tyre()` and `squeal()`. When it starts: `GRIP` in `src/game.c`; the scrub begins at 3/4 of that.
- **The engine**: does it sound like one? `engine_update()`: duty is how hard, `RASP` the exhaust's noise.
- **The new tunes and bridges**: `tools/songs.py`.
- **Steering**: the stick's curve and the d-pad's speed are guesses, in `input_drive()`.
- **The clock**: the Atari's. The tests' driver, which isn't good, just about makes it.

## To check on hardware
- A race for two with eight cars each (Neon City): is it still smooth?

## Bugs worth remembering
- **Engine and tyres made no sound**: the PSG holds a note only at levels no louder than its attack's, which was silent. The recordings measured then
  had music in them, so it wasn't noticed. Listen where there's no music. Test: `engine`.
- **The sky changed halfway down the screen** at a gate: it was changed outside `gfx_show()`.
