/*
 * An engine is made of its exhaust: a soft pulse for each firing, one at half the rate, a little off, that makes it throb, and
 * noise that's open only for a moment at each firing, which rasps on the gas. The revs climb through four gears. Alone, a player
 * hears the nearest car too, from the side it's on. It's all well under the music. The notes are held all through a race, and a
 * held note's level is its decay level, so only that, the pitch, the duty and the pan change.
 */
#include <rp6502.h>
#include "engine.h"
#include "game.h"
#include "xram.h"

#define CH(n, field) (XRAM_PSG + (n) * sizeof(psg_channel_t) + offsetof(psg_channel_t, field))
#define IDLE PSG_FREQ_HZ(38)
#define SILENT 15
#define LOUDEST 8 /* a note is only held at levels no louder than its attack's: never make that SILENT */
enum { FIRE, THROB, RASP, CAR };

static uint16_t revs[2]; /* in the PSG's freq */
static uint8_t meter;
static uint8_t gear[2], shift[2];
static bool running;

static void set_level(uint8_t n, uint8_t l)
{
    xram0_poke8(CH(n, decay), (uint8_t)(l << 4));
}

void engine_start(void)
{
    static const uint8_t wave[4] = {PSG_WAVE_SINE, PSG_WAVE_SINE, PSG_WAVE_NOISE, PSG_WAVE_SINE};
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t w = two ? (i & 1 ? RASP : FIRE) : i; /* for two, a pulse and its rasp each */
        psg_channel_t c = {IDLE, 74, LOUDEST << 4, SILENT << 4, wave[w] | 4, PSG_PAN(!two ? 0 : i < 2 ? -28 : 28) | PSG_GATE, 0};
        xram0_write(XRAM_PSG + i * sizeof(c), &c, sizeof(c));
    }
    revs[0] = revs[1] = IDLE;
    gear[0] = gear[1] = 0;
    running = true;
}

void engine_stop(void)
{
    running = false;
    for (uint8_t n = 0; n < 4; n++)
        xram0_poke8(CH(n, pan_gate), 0);
}

void engine_update(uint8_t p, uint16_t speed, bool gas)
{
    static const uint16_t top[4] = {12 << 8, 24 << 8, 37 << 8, 49 << 8}; /* of each gear */
    if (!running)
        return;
    /* up at a gear's top, and down a little under the last one's */
    uint8_t g = gear[p];
    if (g < 3 && speed >= top[g]) {
        g++;
        shift[p] = 4;
    } else if (g && speed < top[g - 1] - 512) {
        g--;
    }
    gear[p] = g;
    static const uint16_t from[4] = {0, 10 << 8, 22 << 8, 35 << 8}; /* where a gear's revs begin */
    uint16_t over = speed > from[g] ? speed - from[g] : 0;
    uint16_t want = IDLE + (g ? 110 : 0) + g * 24 + (over >> 4) + (over >> 5);
    if (speed < 512 && gas)
        want += PSG_FREQ_HZ(62); /* revving on the line */
    if (shift[p]) {              /* off the gas for the change */
        shift[p]--;
        gas = false;
    }
    revs[p] = want > revs[p] ? revs[p] + ((want - revs[p]) >> 2) : revs[p] - ((revs[p] - want) >> 1);
    if (!p)
        meter = speed < 512 ? (gas ? 3 : 0) : (uint8_t)(over >> 8) / 3 + 1;
    uint16_t f = revs[p];
    if (f < PSG_FREQ_HZ(60))     /* it doesn't idle evenly */
        f += rng_u8() & 7;
    uint8_t ch = two ? p * 2 : FIRE, rasp = two ? ch + 1 : RASP;
    xram0_poke16(CH(ch, freq), f);
    xram0_poke8(CH(ch, duty), gas ? 46 : 74); /* narrower is harder */
    set_level(ch, gas ? 11 : 12);
    xram0_poke16(CH(rasp, freq), f);
    xram0_poke8(CH(rasp, duty), gas ? 80 : 44);
    set_level(rasp, gas ? 12 : 13);
    if (!two) {
        xram0_poke16(CH(THROB, freq), (f >> 1) + 4);
        set_level(THROB, gas ? 12 : 13);
    }
}

uint8_t engine_revs(void)
{
    return meter > 5 ? 5 : meter;
}

void engine_traffic(void)
{
    if (!running)
        return;
    uint8_t near = 255;
    uint16_t best = 0x0300;     /* 8.8 segments */
    for (uint8_t i = 0; i <= car_hi; i++) {
        int16_t a = (int16_t)(cars.ahead[i] >> 8);
        if (a < 0)
            a = -a;
        if ((uint16_t)a < best) {
            best = (uint16_t)a;
            near = i;
        }
    }
    if (near == 255) {
        set_level(CAR, SILENT);
        return;
    }
    /* higher as it comes, lower once it's gone by */
    int16_t closing = (int16_t)(me.speed - cars.speed[near]) >> 7;
    uint16_t f = PSG_FREQ_HZ(66) + (cars.kind[near] & 1 ? 0 : 60) + (uint16_t)(cars.speed[near] >> 7);
    xram0_poke16(CH(CAR, freq), cars.ahead[near] >= 0 ? f + (uint16_t)closing : f - (uint16_t)closing);
    int16_t pan = (cars.x[near] - PX(me)) / 2;
    if (cars.ahead[near] > (int32_t)1 << 16)
        pan /= 2;
    pan = pan > 55 ? 55 : pan < -55 ? -55 : pan;
    xram0_poke8(CH(CAR, pan_gate), PSG_PAN(pan) | PSG_GATE);
    set_level(CAR, best < 0x100 ? 12 : best < 0x200 ? 13 : 14);
}
