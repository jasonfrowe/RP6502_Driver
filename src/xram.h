/* RP6502 XRAM Mapping */

#ifndef XRAM_H
#define XRAM_H

#include <rp6502.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gen/assets.h"
#include "gen/sfx_ids.h"

/* Snippets from the docs, copied unchanged. */
/* https://picocomputer.github.io/sdk.html#xram-memory-map */

/* RIA Keyboard */

#define KEYBOARD_NO_KEY 0
#define KEYBOARD_NUM_LOCK 1
#define KEYBOARD_CAPS_LOCK 2
#define KEYBOARD_SCROLL_LOCK 3

#define KEYBOARD_PRESSED(keys, code) ((keys)[(code) >> 3] & (1 << ((code) & 7)))

#define xreg_ria_keyboard(...) xreg(0, 0, 0, __VA_ARGS__)

typedef struct
{
    uint8_t keys[32];
} keyboard_t; /* layout */

/* RIA Gamepads */

#define GAMEPAD_PLAYERS 4

#define xreg_ria_gamepad(...) xreg(0, 0, 2, __VA_ARGS__)

typedef struct
{
    uint8_t dpad;
    uint8_t sticks;
    uint8_t btn0;
    uint8_t btn1;
    int8_t lx;
    int8_t ly;
    int8_t rx;
    int8_t ry;
    uint8_t l2;
    uint8_t r2;
} gamepad_player_t;

typedef struct
{
    gamepad_player_t player[GAMEPAD_PLAYERS];
} gamepad_t; /* layout */

/* RIA OPL2 */

#define xreg_ria_opl(...) xreg(0, 1, 1, __VA_ARGS__)

typedef struct
{
    uint8_t reg[256];
} opl_t; /* layout */

/* RIA PSG */

#define PSG_CHANNELS 8

#define PSG_WAVE_SINE 0x00
#define PSG_WAVE_SQUARE 0x10
#define PSG_WAVE_SAWTOOTH 0x20
#define PSG_WAVE_TRIANGLE 0x30
#define PSG_WAVE_NOISE 0x40

#define PSG_GATE 0x01

#define PSG_FREQ_HZ(hz) ((hz) * 3u)
#define PSG_PAN(pan) ((uint8_t)((pan) * 2))

#define xreg_ria_psg(...) xreg(0x0, 0x1, 0x00, __VA_ARGS__)

typedef struct
{
    uint16_t freq;
    uint8_t duty;
    uint8_t attack;
    uint8_t decay;
    uint8_t release_wave;
    uint8_t pan_gate;
    uint8_t reserved;
} psg_channel_t;

typedef struct
{
    psg_channel_t channel[PSG_CHANNELS];
} psg_t; /* layout */

/* VGA Canvas */

#define xreg_vga_canvas(...) xreg(1, 0, 0, __VA_ARGS__)

#define CANVAS_CONSOLE 0
#define CANVAS_320X240 1
#define CANVAS_320X180 2
#define CANVAS_640X480 3
#define CANVAS_640X360 4

/* VGA Mode 1: Character */

#define xreg_vga_mode1(...) xreg(1, 0, 1, 1, __VA_ARGS__)

#define MODE1_1BPP 0x00
#define MODE1_4BPPR 0x01
#define MODE1_4BPP 0x02
#define MODE1_8BPP 0x03
#define MODE1_16BPP 0x04

#define MODE1_8X8 0x00
#define MODE1_8X16 0x08

typedef struct
{
    bool x_wrap;
    bool y_wrap;
    int16_t x_pos_px;
    int16_t y_pos_px;
    int16_t width_chars;
    int16_t height_chars;
    uint16_t xram_data_ptr;
    uint16_t xram_palette_ptr;
    uint16_t xram_font_ptr;
} mode1_config_t; /* layout */

typedef struct
{
    uint8_t glyph_code;
    uint8_t bg_fg_index;
} mode1_4bpp_data_t; /* layout */

/* VGA Mode 2: Tile */

#define xreg_vga_mode2(...) xreg(1, 0, 1, 2, __VA_ARGS__)

#define MODE2_1BPP 0x00
#define MODE2_2BPP 0x01
#define MODE2_4BPP 0x02
#define MODE2_8BPP 0x03

#define MODE2_8X8 0x00
#define MODE2_16X16 0x08

typedef struct
{
    bool x_wrap;
    bool y_wrap;
    int16_t x_pos_px;
    int16_t y_pos_px;
    int16_t width_tiles;
    int16_t height_tiles;
    uint16_t xram_data_ptr;
    uint16_t xram_palette_ptr;
    uint16_t xram_tile_ptr;
} mode2_config_t; /* layout */

/* VGA Mode 4: Sprite */

#define xreg_vga_mode4(...) xreg(1, 0, 1, 4, __VA_ARGS__)

#define MODE4_AFFINE_BIT 0x01

#define MODE4_AFFINE_A00 0
#define MODE4_AFFINE_A01 1
#define MODE4_AFFINE_B0 2
#define MODE4_AFFINE_A10 3
#define MODE4_AFFINE_A11 4
#define MODE4_AFFINE_B1 5
#define MODE4_AFFINE_ONE 0x0100

typedef struct
{
    int16_t transform[6];
    int16_t x_pos_px;
    int16_t y_pos_px;
    uint16_t xram_sprite_ptr;
    uint8_t log_size;
    bool has_opacity_metadata;
} mode4_asprite_t; /* layout */

/* VGA Mode 5: Sprite */

#define xreg_vga_mode5(...) xreg(0x1, 0x0, 0x01, 5, __VA_ARGS__)

#define MODE5_2BPP 0x01
#define MODE5_4BPP 0x02
#define MODE5_CUSTOM 0x38
#define MODE5_SIZE(w, h) (uint8_t)(((((h) / 4) - 1) << 4) | (((w) / 4) - 1))

typedef struct
{
    int16_t x_pos_px;
    int16_t y_pos_px;
    uint16_t xram_sprite_ptr;
    uint16_t palette_ptr;
    uint8_t width_height;
    uint8_t attributes;
} mode5_csprite_t; /* layout */

/* VGA Mode 3: Bitmap */

#define xreg_vga_mode3(...) xreg(1, 0, 1, 3, __VA_ARGS__)

#define MODE3_1BPP 0x00
#define MODE3_2BPP 0x01
#define MODE3_4BPP 0x02

typedef struct
{
    bool x_wrap;
    bool y_wrap;
    int16_t x_pos_px;
    int16_t y_pos_px;
    int16_t width_px;
    int16_t height_px;
    uint16_t xram_data_ptr;
    uint16_t xram_palette_ptr;
} mode3_config_t; /* layout */

/* ------------------------------------------------------------------ */
/* 6502 Driver's XRAM.                                                */
/* ------------------------------------------------------------------ */

/* Lines of the screen that have a picture of the road each: 144 for one player, 88 for each of two (gfx.c) */
#define LINES 176
#define SPRITES 64          /* of one picture; for two players, half of them each */
#define TXT_COLS 40
#define TXT_ROWS 16
#define LOGO_SPR (LOGO_W / 64 * (LOGO_H / 4))
#define DIGITS 5            /* the clock's two, and the speed's three */
#define DIGIT_BYTES 960
#define BANNER_BYTES 1536   /* there's room for two, where the title was */
#define TOP_SPR (DIGITS + LOGO_SPR)
#define PCM_BUFFER 768
#define SONG_BUFFER 512

typedef struct
{
    uint16_t c[16];
} palette_t;

/* A sprite palette, times four if it has fades: near to far */
enum { PAL_CAR_A = 0, PAL_CAR_B = 4, PAL_TRUCK_A = 8, PAL_TRUCK_B = 12, PAL_TALL = 16, PAL_LOW = 20, PAL_SIGN = 24, PAL_CAR_RED = 28, PAL_US = 32, PAL_US_BLUE, PAL_FX, PAL_ORB, PAL_MIST, PAL_COUNT };

/* As tools/gen_art.py writes it to each stage's file */
typedef struct
{
    uint8_t road[256]; /* 12 fades of (light, dark) x 4 colours; the mountains'; nothing. In a page, so an address is a low byte */
    palette_t spr[PAL_COUNT];
    palette_t sky;
} stage_pal_t;
_Static_assert(sizeof(stage_pal_t) == PAL_BYTES, "stage_pal_t must match gen_art.py");

/* A line of the text's font, which is 256 glyphs' to mode 1. We have 128, and room for other things */
typedef struct
{
    uint8_t glyph[128];
    palette_t pal;
    mode1_config_t config[2]; /* what shows this line of every row, for each half of the screen */
    uint8_t spare[64];
} font_line_t;
_Static_assert(sizeof(font_line_t) == 256, "font_line_t must match gen_art.py");

typedef struct
{
    /* First, so the OPL2 registers start on a page boundary; and the PSG's 64 bytes must stay in one page. */
    opl_t opl;
    stage_pal_t pal_a; /* this stage's, or the next one's: they take turns */
    psg_t psg;
    stage_pal_t pal_b;
    keyboard_t keyboard;
    gamepad_t gamepad;
    mode3_config_t sky_config[2], haze_config; /* plane 0 */
    mode5_csprite_t orb_spr[2];
    mode3_config_t line[LINES]; /* plane 1 */
    mode5_csprite_t spr[2][SPRITES];
    mode5_csprite_t top_spr[TOP_SPR];
    font_line_t font[8];
    uint16_t digit_pal[3][4]; /* the clock's; when there's little time; and the speed's */
    uint16_t logo_pal[LOGO_H / 4][4];
    mode1_4bpp_data_t txt[TXT_ROWS][TXT_COLS];
    uint8_t song[SONG_BUFFER];
    uint8_t pcm[PCM_BUFFER];
    uint8_t sfx_data[SFX_BLOB_SIZE + 1];

    uint8_t sky[SKY_ROWS * SKY_W / 2];
    uint8_t road[ROAD_BYTES + 1];
    uint8_t pics[PICS_BYTES];
    uint8_t hud[HUD_BYTES];
    uint8_t tall[TALL_BYTES]; /* these three are the stage's */
    uint8_t far[FAR_ROWS * FAR_W / 4];
    uint8_t orb[ORB * ORB / 2];
    uint8_t low[LOW_BYTES];
} xram_layout_t;

#define XRAM_OPL offsetof(xram_layout_t, opl)
#define XRAM_PSG offsetof(xram_layout_t, psg)
#define XRAM_PAL_A offsetof(xram_layout_t, pal_a)
#define XRAM_PAL_B offsetof(xram_layout_t, pal_b)
_Static_assert((XRAM_OPL & 0xFF) == 0, "The OPL2 registers must start on a page boundary.");
_Static_assert((XRAM_PSG >> 8) == ((XRAM_PSG + sizeof(psg_t) - 1) >> 8), "The PSG must be in one page.");
_Static_assert((XRAM_PAL_A & 0xFF) == 0 && (XRAM_PAL_B & 0xFF) == 0, "The road's palettes must start on a page boundary.");
_Static_assert(sizeof(xram_layout_t) <= 0xFF00u, "Too much XRAM.");

#define XRAM_KEYBOARD offsetof(xram_layout_t, keyboard)
#define XRAM_GAMEPAD offsetof(xram_layout_t, gamepad)
#define XRAM_SKY_CONFIG offsetof(xram_layout_t, sky_config)
#define XRAM_HAZE_CONFIG offsetof(xram_layout_t, haze_config)
#define XRAM_ORB_SPR offsetof(xram_layout_t, orb_spr)
#define XRAM_LINE offsetof(xram_layout_t, line)
#define XRAM_SPR offsetof(xram_layout_t, spr)
#define XRAM_TOP_SPR offsetof(xram_layout_t, top_spr)
#define XRAM_FONT offsetof(xram_layout_t, font)
#define XRAM_DIGIT_PAL offsetof(xram_layout_t, digit_pal)
#define XRAM_LOGO_PAL offsetof(xram_layout_t, logo_pal)
#define XRAM_TXT offsetof(xram_layout_t, txt)
#define XRAM_SONG offsetof(xram_layout_t, song)
#define XRAM_PCM offsetof(xram_layout_t, pcm)
#define XRAM_SFX_DATA offsetof(xram_layout_t, sfx_data)
#define XRAM_SKY offsetof(xram_layout_t, sky)
#define XRAM_ROAD offsetof(xram_layout_t, road)
#define XRAM_PICS offsetof(xram_layout_t, pics)
#define XRAM_HUD offsetof(xram_layout_t, hud)
#define XRAM_TALL offsetof(xram_layout_t, tall)
#define XRAM_FAR offsetof(xram_layout_t, far)
#define XRAM_ORB offsetof(xram_layout_t, orb)
#define XRAM_LOW offsetof(xram_layout_t, low)

#endif
