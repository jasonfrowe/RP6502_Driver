/*
 * The screen. Plane 0 has the sky, and the sun or the moon. Plane 1 has the road: a line of the screen each has a mode 3 of its
 * own, one line high, that shows a picture of a road of the right width. That's how MARIA did it. Over it are the scenery and the
 * cars, as sprites in two lists that take turns. Plane 2 has the text, and the clock.
 */
#include <fcntl.h>
#include <rp6502.h>
#include <string.h>
#include <unistd.h>
#include "game.h"
#include "xram.h"

extern uint8_t line_img[], line_pal[];
void send_lines(uint8_t n);

/* For send_lines(), in pairs: a line's picture, its width, its place, its palette */
#define FIELD(f) XRAM_LINE + offsetof(mode3_config_t, f), XRAM_LINE + offsetof(mode3_config_t, f) + 1
const uint16_t line_field[8] = {FIELD(xram_data_ptr), FIELD(width_px), FIELD(x_pos_px), FIELD(xram_palette_ptr)};
uint8_t pal_page;
uint16_t pal_at;
bool sky_new;

uint8_t pic_w[PIC_COMMON + 2 * SIZES], pic_h[PIC_COMMON + 2 * SIZES];
uint16_t pic_at[PIC_COMMON + 2 * SIZES];

static uint8_t list, count[2]; /* the sprites being drawn, and how many each player has */
static uint8_t left;           /* how many more there's room for */

#define PLAYER_SPR (SPRITES / 2)
#define TOP_BASE 118 /* the bottom line of the upper half of a split screen; the lower half begins at 121 */

#define RGB(r, g, b) (uint16_t)((r) | (g) << 6 | (b) << 11 | 0x20)
static void config(uint16_t at, bool xw, bool yw, int16_t y, int16_t w, int16_t h, uint16_t data, uint16_t pal)
{
    mode3_config_t c = {xw, yw, 0, y, w, h, data, pal};
    xram0_write(at, &c, sizeof(c));
}

void gfx_init(void)
{
    gfx_off();
    static const uint16_t digits[3][4] = {{0, RGB(1, 1, 4), RGB(24, 27, 31), RGB(31, 31, 31)}, {0, RGB(1, 1, 4), RGB(31, 6, 4), RGB(31, 18, 8)}, {0, RGB(1, 1, 4), RGB(31, 19, 3), RGB(31, 29, 12)}};
    xram0_write(XRAM_DIGIT_PAL, digits, sizeof(digits));
    for (uint8_t i = 0; i < PIC_COMMON; i++) {
        pic_w[i] = common_w[i];
        pic_h[i] = common_h[i];
        pic_at[i] = XRAM_PICS + common_at[i];
    }
    pal_at = XRAM_PAL_A;
}

void gfx_off(void)
{
    xreg_vga_canvas(CANVAS_320X240); /* turns every plane off */
}

#define SPRITES_OFF 300

static void digit(uint8_t i, int16_t x, bool on, uint8_t d, uint8_t pal)
{
    mode5_csprite_t s = {x, on && !two ? 2 : SPRITES_OFF, XRAM_HUD + (uint16_t)d * 96, XRAM_DIGIT_PAL + pal * 8, MODE5_SIZE(16, 24), MODE5_2BPP};
    xram0_write(XRAM_TOP_SPR + i * sizeof(s), &s, sizeof(s));
}

void gfx_digits(uint8_t n, bool low)
{
    uint8_t tens = 0;
    while (n >= 10) {
        n -= 10;
        tens++;
    }
    digit(0, 150, true, tens, low);
    digit(1, 166, true, n, low);
}

void gfx_speed(uint8_t n)
{
    uint8_t h = 0, t = 0;
    bool any = n >= 100;
    while (n >= 100) {
        n -= 100;
        h++;
    }
    while (n >= 10) {
        n -= 10;
        t++;
    }
    digit(2, 221, any, h, 2);
    digit(3, 236, any || t, t, 2);
    digit(4, 251, true, n, 2);
}

/* The title, and in its place the banners: LOGO_SPR sprites of 64 x 4, with a palette for each 4 lines */
static void strips(uint8_t from, uint8_t rows, int16_t y)
{
    uint16_t at = XRAM_TOP_SPR + (DIGITS + from * (LOGO_W / 64)) * sizeof(mode5_csprite_t), img = XRAM_HUD + DIGIT_BYTES + (uint16_t)from * LOGO_W;
    for (uint8_t k = from; k < from + rows; k++, y += 4)
        for (uint8_t x = 0; x < LOGO_W / 64; x++) {
            mode5_csprite_t s = {32 + 64 * x, y, img, XRAM_LOGO_PAL + k * 8, MODE5_SIZE(64, 4), MODE5_2BPP};
            xram0_write(at, &s, sizeof(s));
            at += sizeof(s);
            img += 64;
        }
}

void gfx_logo(bool on)
{
    banner_off();
    if (on) {
        int fd = open("ROM:logo.bin", O_RDONLY); /* the banners have been where it was */
        read_xram(XRAM_HUD + DIGIT_BYTES, LOGO_W / 4 * LOGO_H, fd);
        close(fd);
        xram0_write(XRAM_LOGO_PAL, logo_pal, sizeof(logo_pal));
        strips(0, LOGO_H / 4, 22);
        for (uint8_t i = 0; i < DIGITS; i++)
            digit(i, 0, false, 0, 0);
    } else {
        strips(0, 6, two ? 14 : 38);
        strips(6, 6, two ? 135 : 66);
        banner_off();
    }
}

/* Far enough aside, it's off the screen */
void gfx_banner(uint8_t slot, int16_t x)
{
    uint16_t at = XRAM_TOP_SPR + (DIGITS + slot * (LOGO_SPR / 2)) * sizeof(mode5_csprite_t);
    x += 32;
    for (uint8_t k = 0; k < LOGO_SPR / 2; k++) {
        xram0_poke16(at, (uint16_t)(x + (k & 3) * 64));
        at += sizeof(mode5_csprite_t);
    }
}

/* The sky, in line with the horizon: the picture's is at line 135 */
static int16_t sky_y(uint8_t i)
{
    return two ? (i ? 35 : -86) : 0;
}

void gfx_sky(void)
{
    uint16_t pal = pal_at + offsetof(stage_pal_t, sky);
    pal_page = (uint8_t)(pal_at >> 8);
    for (uint8_t i = 0; i < 2; i++)
        config(XRAM_SKY_CONFIG + i * sizeof(mode3_config_t), true, false, sky_y(i), SKY_W, SKY_ROWS, XRAM_SKY, pal);
    config(XRAM_HAZE_CONFIG, true, true, 0, SKY_W, 1, XRAM_SKY + (SKY_ROWS - 1) * (SKY_W / 2), pal); /* its last line, all the way down */
}

/* The sun, or what there is: it goes round with the mountains */
static void orb(uint8_t i)
{
    int16_t x = 200 - (int16_t)((me.scroll >> 7) & 511);
    if (x < -ORB)
        x += 512;
    int16_t y = two ? (i ? 137 : 16) : 62;
    if (hill_dn >= FAR_ROWS)    /* it's changed while the mountains are down */
        y = SPRITES_OFF;
    mode5_csprite_t s = {x, y, XRAM_ORB, pal_at + offsetof(stage_pal_t, spr) + PAL_ORB * sizeof(palette_t), MODE5_SIZE(ORB, ORB), MODE5_4BPP};
    xram0_write(XRAM_ORB_SPR + i * sizeof(s), &s, sizeof(s));
}

static void half(uint8_t i)
{
    line0 = two && i == 0 ? 88 : 0;
    base_y = two && i == 0 ? TOP_BASE : 239;
}

static void program(uint8_t i, uint8_t top, uint8_t end)
{
    uint8_t sky_end = (uint8_t)(two ? sky_y(i) + SKY_ROWS : SKY_ROWS);
    uint16_t sky = XRAM_SKY_CONFIG + i * sizeof(mode3_config_t);
    xreg_vga_mode3(MODE3_4BPP, sky, 0, top, sky_end);
    xreg_vga_mode3(MODE3_4BPP, XRAM_HAZE_CONFIG, 0, sky_end, end);
    xreg_vga_mode5(MODE5_CUSTOM, XRAM_ORB_SPR + i * sizeof(mode5_csprite_t), 1, 0, top, end);
    half(i);
    for (uint8_t r = 0; r < nlines; r++) {
        uint16_t at = XRAM_LINE + (uint16_t)(uint8_t)(line0 + r) * sizeof(mode3_config_t);
        uint8_t y = (uint8_t)(base_y - r);
        config(at, true, false, y, 4, 1, XRAM_ROAD, pal_at);
        xreg_vga_mode3(MODE3_2BPP, at, 1, y, y + 1);
    }
}

/* The text, from its first line to end: each line has the font's palette for its line of the letters */
static void text_program(uint8_t i, uint8_t top, uint8_t end)
{
    int16_t y = two ? (int16_t)top - 6 : -4;
    for (uint8_t l = 0; l < 8; l++) {
        uint16_t line = XRAM_FONT + (uint16_t)l * sizeof(font_line_t);
        mode1_config_t t = {false, false, 0, y, TXT_COLS, TXT_ROWS / (two ? 2 : 1), XRAM_TXT + (i ? TXT_ROWS / 2 * TXT_COLS * 2 : 0), line + offsetof(font_line_t, pal), XRAM_FONT};
        xram0_write(line + offsetof(font_line_t, config) + i * sizeof(t), &t, sizeof(t));
    }
    for (uint8_t v = top; v < end; v++) {
        uint16_t line = XRAM_FONT + (uint16_t)((uint8_t)(v - y) & 7) * sizeof(font_line_t);
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, line + offsetof(font_line_t, config) + i * sizeof(mode1_config_t), 2, v, v + 1);
    }
}

void gfx_mode(void)
{
    gfx_off();
    gfx_sky();
    orb(0);
    orb(1);
    if (two) {
        program(0, 0, TOP_BASE + 1);
        program(1, 121, 240);
        text_program(0, 0, 58);
        text_program(1, 121, 179);
    } else {
        program(0, 0, 240);
        text_program(0, 0, TXT_ROWS * 8 - 4);
    }
    xreg_vga_mode5(MODE5_CUSTOM, XRAM_TOP_SPR, TOP_SPR, 2, 0, two ? 180 : 100);
}

/* ---------------------------------------------------------------- pictures */

/* A picture with its middle at x and its foot on a line, counted from the bottom; none of it is below line clip. Straight to XRAM:
 * nothing else may use RW0 while a list is written */
NOINLINE void sprite(uint8_t pic, int16_t x, int16_t row, uint8_t clip, int8_t pal, bool flip)
{
    uint8_t w = pic_w[pic], h = pic_h[pic];
    if (!h || !left)
        return;
    x -= w >> 1;
    if (x >= 320 || x <= -(int16_t)w)
        return;
    int16_t y = base_y + 1 - row - h;
    if (y > base_y)
        return;
    if (clip > row) {           /* its foot is behind a hill: to the nearest 4 lines, as sprites come in no other heights */
        int16_t hidden = clip - row;
        if (hidden + 2 >= h)
            return;
        h = (uint8_t)(h - hidden + 2) & ~3;
        if (!h)
            return;
    }
    uint16_t img = pic_at[pic], p = pal_at + offsetof(stage_pal_t, spr) + (uint16_t)(pal * (int16_t)sizeof(palette_t));
    uint8_t w1 = w > 64 ? 64 : w, w2 = w - w1;
    uint8_t attr = flip ? MODE5_4BPP | 0x10 : MODE5_4BPP;
    if (flip)
        x += w2;
    uint16_t second = img + (uint16_t)pic_h[pic] * 32;
    for (;;) {
        uint16_t at = img;
        int16_t yy = y;
        uint8_t hh = h;
        while (hh && left) {    /* 64 lines at a time, at most */
            uint8_t part = hh > 64 ? 64 : hh;
            RIA.rw0 = (uint8_t)x;
            RIA.rw0 = (uint8_t)(x >> 8);
            RIA.rw0 = (uint8_t)yy;
            RIA.rw0 = (uint8_t)(yy >> 8);
            RIA.rw0 = (uint8_t)at;
            RIA.rw0 = (uint8_t)(at >> 8);
            RIA.rw0 = (uint8_t)p;
            RIA.rw0 = (uint8_t)(p >> 8);
            RIA.rw0 = (uint8_t)((part - 4) << 2) | (uint8_t)((w1 >> 2) - 1);
            RIA.rw0 = attr;
            left--;
            hh -= part;
            yy += part;
            at += (uint16_t)w1 * 32;
        }
        if (!w2)
            break;
        x += flip ? -(int16_t)w2 : 64;
        w1 = w2;
        w2 = 0;
        img = second;
    }
}

static void view(uint8_t i, bool on)
{
    half(i);
    uint32_t pos = me.pos;
    int32_t px = me.px;
    static int32_t ahead[NCAR];
    if (on) {                   /* half a step on: where everybody will be */
        me.pos += me.speed;
        me.px += me.vx >> 1;
        for (uint8_t c = car_lo; c <= car_hi; c++) {
            ahead[c] = cars.ahead[c];
            cars.ahead[c] += (int32_t)cars.speed[c] - me.speed;
        }
    }
    road();
    hills();
    uint8_t room = two ? PLAYER_SPR : SPRITES;
    uint16_t at = XRAM_SPR + (uint16_t)list * sizeof(mode5_csprite_t[SPRITES]) + (i ? sizeof(mode5_csprite_t[PLAYER_SPR]) : 0);
    RIA.addr0 = at;
    RIA.step0 = 1;
    left = room - 6;            /* there's always room for our own car */
    things();
    left += 6;
    us();
    count[i] = room - left;
    if (on) {
        me.pos = pos;
        me.px = px;
        for (uint8_t c = car_lo; c <= car_hi; c++)
            cars.ahead[c] = ahead[c];
    }
}

void gfx_picture(bool on)
{
    if (two) {
        rival();
        view(0, on);
        swap_me();
        rival();
        view(1, on);
        swap_me();
    } else {
        view(0, on);
    }
}

void gfx_show(void)
{
    if (sky_new) {
        sky_new = false;
        gfx_sky();
    }
    /* The sprites' list is changed at once, and the lines are far ahead of the screen's */
    uint16_t at = XRAM_SPR + (uint16_t)list * sizeof(mode5_csprite_t[SPRITES]);
    if (two) {
        xreg_vga_mode5(MODE5_CUSTOM, at, count[0], 1, 0, TOP_BASE + 1);
        xreg_vga_mode5(MODE5_CUSTOM, at + sizeof(mode5_csprite_t[PLAYER_SPR]), count[1], 1, 121, 240);
        send_lines(LINES);
        orb(0);
        swap_me();
        orb(1);
        swap_me();
    } else {
        xreg_vga_mode5(MODE5_CUSTOM, at, count[0], 1, 0, 240);
        send_lines(nlines);
        orb(0);
    }
    list ^= 1;
}
