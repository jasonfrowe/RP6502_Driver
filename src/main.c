/* 6502 DRIVER, for the Picocomputer 6502: a drive in perspective, after 7800 Driver for the Atari 7800. */
#include <rp6502.h>
#include "engine.h"
#include "game.h"
#include "input.h"
#include "music.h"
#include "sfx.h"

uint8_t frame;            /* frames shown */
volatile uint8_t debug_stage, debug_bot; /* the tests poke these: the stage a game starts at; the car drives itself (2: in a race, nobody wins by a lead; 4, 5: as the computer on NORMAL and HARD) */
uint16_t late, pictures;  /* and read these: pictures that took more than two frames, and all of them */
uint8_t took[4];          /* how many frames they took */

int main(void)
{
    static uint8_t vs, due;
    math_init();
    save_load();
    gfx_init();
    input_init();
    music_init();
    sfx_init();
    game_init();
    vs = RIA.vsync;
    for (;;) {
        /* Two players' pictures take more than a frame, and so does the one at a gate: they wait for the next to start, or the beam
         * would show half of each. Alone, one that's a little late is shown at once, before the beam has got far */
        uint8_t from = two || sky_new ? RIA.vsync : vs;
        while (from == RIA.vsync) {}
        uint8_t n = RIA.vsync - vs;
        vs += n;
        gfx_show();
        banner_update(n);
        frame += n;
        pictures++;
        took[n > 3 ? 3 : n]++;
        if (n > 2)
            late++;

        for (uint8_t i = n > 4 ? 4 : n; i; i--)
            sfx_update();
        music_update(n);
        /* The game takes a step for every two frames gone by, however long a picture takes. If it takes only one,
         * every other picture is drawn from half a step further on */
        due += n;
        if (due > 7)
            due = 7;
        while (due >= 2) {
            due -= 2;
            input_update();
            game_step();
            hud_step();
            tyres();
            if (two) {
                bool first = !who;
                engine_update(!first, me.speed, me.gas || me.autop);
                engine_update(first, other.speed, other.gas || other.autop);
            } else {
                engine_update(0, me.speed, me.gas && state != ST_OVER);
                engine_traffic();
            }
        }
        if (!two && state != ST_PAUSE)
            load_step();
        gfx_picture(due && state != ST_PAUSE);
    }
}
