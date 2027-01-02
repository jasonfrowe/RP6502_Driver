# 6502 Driver

A drive in perspective for the [**RP6502 Picocomputer**](https://picocomputer.github.io/): six roads against the clock, or a race on a split screen with a friend or the computer. It's a port of *7800 Driver* for the Atari 7800, which needed paddles, an AstroCart's math unit, and a cartridge for each mode. This needs a gamepad or a keyboard, and one ROM.

<!-- rp6502
preset: llvm-mos/Release
publish: RP6502_Driver.zip
frames: 120
-->
[![6502 Driver: the title, five of the roads and a race on a split screen](screenshots/driver.gif)](https://jasonfrowe.github.io/RP6502_Driver/RP6502_Driver/)

[Play it in your browser](https://jasonfrowe.github.io/RP6502_Driver/RP6502_Driver/), with a gamepad or a keyboard.

📖 **[Read the 12-page manual (5"×7" PDF)](docs/manual/6502_Driver_Manual_5x7.pdf)**

| | |
|---|---|
| ![Palm Coast](screenshots/coast.png) | ![Red Mesa](screenshots/mesa.png) |
| ![Foggy Moor](screenshots/fog.png) | ![Neon City](screenshots/neon.png) |
| ![Pine Pass](screenshots/pass.png) | ![Two players](screenshots/two.png) |

## Playing

| | Gamepad | Player 1's keys | Player 2's keys |
|---|---|---|---|
| Steer | left stick or d-pad | A, D | Left, Right |
| Gas | A or right trigger | Space or W | Enter or Up |
| Brake | X, B or left trigger | S | Down |
| Pause: a menu, with the title screen | Start | P or Esc | P or Esc |
| Menus: choose, back | A, B | Space, Backspace or Esc | Enter, Esc |
| Leave the game, if started from the [Arcade](https://github.com/jasonfrowe/RP6502_Arcade) or another launcher | QUIT, on the title | | |

For one player, or against the computer, both sets of keys work, and Enter is the pause.

**One player.** Reach the gate before time runs out. Each gate adds time, and pays 100 points for every second left. After the sixth stage they come round again, with more traffic, and gates that give less and less time. Passing a car pays 100 points, more for each pass in a row, and double if it's close. Lift off for bends: the tyres scrub, then squeal and smoke as they let go. Running into the back of a car costs half its speed. A tree or a sign stops you. Up and down on the title choose NORMAL or HARD, which starts with the second round's traffic, and gates that give less and less from the start. Each level's five best scores are saved.

**Against the computer, or two players.** A race to the gate, the best of three. Being 200 segments ahead wins too. Choose a road with left and right, and hear its tune; the race starts when everybody has pressed A (or Space, or Enter). Each has a clock, and drives on to the gate for a time of their own. The computer is EASY, NORMAL or HARD: choose with up and down. The roads are the one-player game's, in the same order and with as much traffic, and both of you are in the same traffic. Side by side you can shove each other, and steering into it shoves harder.

## Sound

All three of the Picocomputer's sound devices play at once: the OPL2 has the music, on all nine channels, with a tune for each stage; the PSG the engine, the wind, cars going by and the chimes; and the PCM device samples of tyres, gravel and crashes.

## Building

It needs CMake 3.28, Python 3 and [llvm-mos](https://picocomputer.github.io/sdk.html#sdk-install).

```bash
cmake --preset llvm-mos/Release
cmake --build --preset llvm-mos/Release -j8
build/llvm-mos/release/RP6502_Driver/rp6502-emu build/llvm-mos/release/RP6502_Driver/RP6502_Driver.rp6502
python3 tests/run.py
```

The pictures and music are drawn and written by scripts, and what they make is in the repository, so a build doesn't run them. To change them, `pip install -r requirements.txt`, then run `tools/gen_art.py`, `tools/gen_music.py` or `tools/gen_sfx.py`. The stages are in `tools/stages.py`.

On each push to `main`, `.github/workflows/web.yml` builds the game and publishes the web player to GitHub Pages.

The manual's text is `docs/manual/manual.html`; `tools/make_manual.py` takes its pictures from the built game and prints the PDF.

## Licence

GPL-3.0: see [LICENSE](LICENSE). The Picocomputer SDK's own files in `tools/` keep their licences: `tools/rp6502.py` names its own.
