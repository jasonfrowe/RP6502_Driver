/*
 * The text, 40 columns, straight to XRAM, and the banners. For two players the lower half of the screen has rows 8 up. A colour
 * is another one on each line of a character (tools/lettering.py), which shades the letters and makes the panels' edges.
 */
#include <fcntl.h>
#include <rp6502.h>
#include <string.h>
#include <unistd.h>
#include "engine.h"
#include "game.h"
#include "xram.h"

/* The font's own codes, as in tools/lettering.py */
#define G_BAR 1 /* to 9: an eighth more each */
#define G_SLANT_L 10
#define G_SLANT_R 14
#define G_SEG 18
#define G_CORNER 19
#define G_WATCH 23

#define ROW_PASS 5

uint8_t msg_t;
static uint8_t turn;
static uint8_t back; /* the colour behind the text, shifted up */

static void at(uint8_t row, uint8_t col)
{
    RIA.addr0 = XRAM_TXT + (uint16_t)(row * 40 + col) * 2;
    RIA.step0 = 1;
}

static void behind(uint8_t colour)
{
    back = (uint8_t)(colour << 4);
}

static void put(uint8_t c, uint8_t colour)
{
    RIA.rw0 = c;
    RIA.rw0 = colour | back;
}

void text_char(uint8_t row, uint8_t col, char c, uint8_t colour)
{
    behind(C_PILL);
    at(row, col);
    put((uint8_t)c, colour);
}

static void words(uint8_t row, uint8_t col, const char *s, uint8_t colour)
{
    at(row, col);
    while (*s)
        put((uint8_t)*s++, colour);
}

void text_put(uint8_t row, uint8_t col, const char *s, uint8_t colour)
{
    behind(C_PILL);
    words(row, col, s, colour);
}

/* n cells of a row, of one colour */
static void fill(uint8_t row, uint8_t col, uint8_t n, uint8_t colour)
{
    behind(colour);
    at(row, col);
    while (n--)
        put(' ', 0);
}

void text_clear(void)
{
    msg_t = 0;
    for (uint8_t r = 0; r < TXT_ROWS; r++)
        fill(r, 0, 40, C_NONE);
}

void text_rows_clear(uint8_t row, uint8_t rows)
{
    for (; rows; rows--)
        fill(row++, 0, 40, C_NONE);
}

/* A row of a panel's edge, with round corners */
static void edge(uint8_t row, uint8_t col, uint8_t w, uint8_t colour, uint8_t corner)
{
    fill(row, col + 1, w - 2, colour);
    behind(C_NONE);
    at(row, col);
    put(corner, colour);
    at(row, col + w - 1);
    put(corner + 1, colour);
}

/* A dark panel for rows of text; its edges are in the row above and the row below */
void text_panel(uint8_t row, uint8_t rows, uint8_t col, uint8_t w)
{
    edge(row - 1, col, w, C_CAP_TOP, G_CORNER);
    for (; rows; rows--)
        fill(row++, col, w, C_PILL);
    edge(row, col, w, C_CAP_END, G_CORNER + 2);
}

void text_mid(uint8_t row, const char *s, uint8_t colour)
{
    text_put(row, (uint8_t)(40 - strlen(s)) / 2, s, colour);
}

static void number(uint8_t row, uint8_t col, uint16_t v, uint8_t digits, char pad, uint8_t colour)
{
    static const uint16_t tens[5] = {10000, 1000, 100, 10, 1};
    at(row, col);
    bool any = false;
    for (uint8_t i = 5 - digits; i < 5; i++) {
        char d = '0';
        while (v >= tens[i]) {
            v -= tens[i];
            d++;
        }
        any |= d != '0' || i == 4;
        put((uint8_t)(any ? d : pad), colour);
    }
}

void text_num(uint8_t row, uint8_t col, uint16_t v, uint8_t digits, char pad, uint8_t colour)
{
    behind(C_PILL);
    number(row, col, v, digits, pad, colour);
}

/* ---- banners: two lines of big letters, that slide in, stay a while, and slide out ---- */

#define BANNER_FILE (48 + BANNER_BYTES)
#define SLIDE 9
static const int16_t slide[SLIDE] = {0, 4, 14, 32, 60, 100, 154, 224, 320};
static int banner_fd = -1;
static struct
{
    uint8_t in, hold, out; /* pictures left of each */
    bool on;
} banners[2];

void banner(uint8_t slot, uint8_t id, uint8_t hold)
{
    if (banner_fd < 0)
        banner_fd = open("ROM:banners.bin", O_RDONLY);
    if (banner_fd < 0)
        return;
    gfx_banner(slot, BANNER_OFF);
    if (msg_t && !two) {        /* what a pass paid is in the way */
        msg_t = 0;
        text_rows_clear(ROW_PASS - 1, 3);
    }
    lseek(banner_fd, (long)id * BANNER_FILE, 0);
    read_xram(XRAM_LOGO_PAL + slot * 48, 48, banner_fd);
    read_xram(XRAM_HUD + DIGIT_BYTES + slot * BANNER_BYTES, BANNER_BYTES, banner_fd);
    banners[slot].in = SLIDE;
    banners[slot].hold = hold;
    banners[slot].out = SLIDE;
    banners[slot].on = true;
}

void banner_off(void)
{
    for (uint8_t i = 0; i < 2; i++) {
        banners[i].on = false;
        gfx_banner(i, BANNER_OFF);
    }
}

bool banner_on(uint8_t slot)
{
    return banners[slot].on;
}

/* After each picture, n frames on */
void banner_update(uint8_t n)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (!banners[i].on)
            continue;
        for (uint8_t k = n; k; k--) {
            if (banners[i].in) {
                banners[i].in--;
            } else if (banners[i].hold) {
                if (banners[i].hold != BANNER_STAY)
                    banners[i].hold--;
            } else if (banners[i].out) {
                banners[i].out--;
            }
        }
        if (banners[i].in)
            gfx_banner(i, slide[banners[i].in - 1]);
        else if (banners[i].hold)
            gfx_banner(i, 0);
        else if (banners[i].out)
            gfx_banner(i, -slide[SLIDE - banners[i].out]);
        else {
            banners[i].on = false;
            gfx_banner(i, BANNER_OFF);
        }
    }
}

/* ---- one player: three leaning panels, half a row off the top (gfx_mode), with the clock in the middle ---- */

static const uint8_t panel_row[4] = {C_TOP, C_ROW1, C_ROW2, C_BASE};

void hud_stage(void)
{
    behind(C_ROW2);
    number(2, 10, (round_ - hard) * 6 + stage + 1, 2, '0', hard ? C_RED : C_WHITE);
}

void hud_start(void)
{
    text_rows_clear(0, 4);
    for (uint8_t r = 0; r < 4; r++) {
        uint8_t c = panel_row[r];
        fill(r, 0, 14, c);
        fill(r, 16, 8, c);
        fill(r, 27, 13, c);
        behind(C_NONE);
        at(r, 14);
        put(G_SLANT_R + r, c);
        put(G_SLANT_L + r, c);
        at(r, 24);
        put(G_SLANT_R + r, c);
        at(r, 26);
        put(G_SLANT_L + r, c);
    }
    behind(C_ROW1);
    words(1, 1, "SCORE", C_GREY);
    words(1, 9, "STAGE", C_GREY);
    at(1, 16);
    put(G_WATCH, C_CYAN);
    put(G_WATCH + 1, C_CYAN);
    behind(C_ROW2);
    at(2, 16);
    put(G_WATCH + 2, C_CYAN);
    put(G_WATCH + 3, C_CYAN);
    words(2, 35, "KM/H", C_GREY);
    hud_stage();
    gfx_digits(timer, false);
    gfx_speed(0);
}

/* How far we've come, in n cells: to an eighth of one */
static void bar(uint8_t row, uint8_t col, uint8_t n, uint8_t trough)
{
    uint16_t done = SEG(me) - gate_was, all = gate_at - gate_was;
    uint8_t full = done >= all ? n * 8 : (uint8_t)(mulu(done, n * 8) / all);
    behind(trough);
    at(row, col);
    for (; n; n--) {
        uint8_t k = full > 8 ? 8 : full;
        full -= k;
        put(G_BAR + k, C_YELLOW);
    }
}

static uint16_t kmh(void) /* x 5 */
{
    return (uint16_t)(mulu(me.speed, 5) >> 8);
}

void hud_pass(uint16_t tens, bool close, uint8_t chain)
{
    uint8_t w = chain > 1 ? 18 : 14, col = (40 - w) / 2;
    text_rows_clear(ROW_PASS - 1, 3);
    text_panel(ROW_PASS, 1, col, w);
    text_put(ROW_PASS, col + 1, close ? "CLOSE!" : " PASS", close ? C_RED : C_WHITE);
    text_num(ROW_PASS, col + 8, tens, 3, '+', C_YELLOW);
    text_char(ROW_PASS, col + 11, '0', C_YELLOW);
    if (chain > 1) {
        text_char(ROW_PASS, col + 14, 'x', C_CYAN);
        text_num(ROW_PASS, col + 15, chain, 1, ' ', C_CYAN);
    }
    msg_t = 70;
}

/* Once a step; a part each time */
void hud_step(void)
{
    if (msg_t && !(msg_t -= msg_t > 1 ? 2 : 1))
        text_rows_clear(ROW_PASS - 1, 3);
    if (two) {
        hud_two();
        return;
    }
    if (state == ST_TITLE)
        return;
    switch (++turn & 3) {
    case 0:
        behind(C_ROW2);
        number(2, 1, score, 5, ' ', C_YELLOW);
        put('0', C_YELLOW);
        break;
    case 1:
        gfx_speed((uint8_t)kmh());
        break;
    case 2:
        gfx_digits(timer, timer < 11 && (state == ST_RACE || state == ST_OVER));
        break;
    default:
        bar(3, 1, 12, C_TROUGH_END);
    }
    if (turn & 1) {             /* the revs */
        uint8_t r = engine_revs();
        behind(C_ROW1);
        at(1, 34);
        for (uint8_t i = 0; i < 5; i++)
            put(G_SEG, i >= r ? C_PILL : i < 2 ? C_GREEN : i < 4 ? C_YELLOW : C_RED);
    }
}

/* ---- two players: a row of three panels each ---- */

void hud_two_start(uint8_t p, const char *name, uint8_t wins)
{
    static const uint8_t col[3] = {0, 15, 29}, wide[3] = {13, 12, 11};
    uint8_t row = p ? 8 : 0;
    text_rows_clear(row, 3);
    for (uint8_t i = 0; i < 3; i++) {
        fill(row, col[i], wide[i], C_PILL);
        text_panel(row + 1, 1, col[i], wide[i]);
        fill(row, col[i], wide[i], C_PILL);
    }
    text_put(row + 1, 1, name, p ? C_CYAN : C_RED);
    for (uint8_t i = 0; i < 2; i++)
        text_char(row + 1, 10 + i, i < wins ? '*' : '.', i < wins ? C_YELLOW : C_GREY);
    text_put(row + 1, 35, "KM/H", C_GREY);
}

/* A part each time, for one of them */
void hud_two(void)
{
    if (state == ST_PAUSE)
        return;
    turn++;
    if (turn & 1)
        swap_only();
    uint8_t row = who ? 9 : 1;
    if (turn & 2) {
        text_num(row, 31, kmh(), 3, ' ', C_WHITE);
        if (state != ST_WAIT && state != ST_READY) {
            bool ahead = me.pos >= other.pos;
            if (me.time || other.time) /* whoever's home has stopped */
                ahead = me.time && (!other.time || me.time <= other.time);
            text_put(row, 16, ahead ? "1ST" : "2ND", ahead ? C_GREEN : C_GREY);
            uint16_t t = (me.time ? me.time : race_t) / 3; /* 30 steps a second */
            text_num(row, 4, t / 10, 3, ' ', me.time ? C_YELLOW : C_WHITE);
            text_char(row, 7, '.', me.time ? C_YELLOW : C_WHITE);
            text_num(row, 8, t % 10, 1, ' ', me.time ? C_YELLOW : C_WHITE);
        }
    } else {
        bar(row, 20, 6, C_TROUGH);
    }
    if (turn & 1)
        swap_only();
}
