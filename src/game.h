#ifndef GAME_H
#define GAME_H

/*
 * What the modules share. The game is the Atari 7800's, whose numbers are kept: a step is two frames, 30 a second. Distances along
 * the road are in segments, about 6 m; across it in pixels of a screen 160 wide, at its bottom edge, where the kerb is at 96.
 */

#include <stdbool.h>
#include <stdint.h>
#include "gen/assets.h"

#define NOINLINE __attribute__((noinline))

/* ---- the road ahead (track.c) ---- */

#define NUM_STAGES 6
#define KMAX 22    /* how many corners we see */
#define CARSEE 14  /* and how far cars show: beyond, they're a dot or two */
#define CLEAR 25   /* sight, but in fog */
#define HIDE 3     /* in fog, cars show this many segments nearer than the road does */

/* What stands at a segment: tools/stages.py */
#define IT_RIGHT 0x80
#define IT_LEFT 0x40
#define IT_FAR 0x20
enum { IT_NONE = 0, IT_TALL = 2, IT_LOW, IT_CHEVL, IT_CHEVR, IT_GATE };

/* The start of a stage's file, as tools/gen_art.py writes it */
typedef struct
{
    uint16_t length;
    uint8_t time, extra, sight, song;
    char name[21];
    uint8_t spare[5];
    uint8_t script[128];
    uint8_t tall_w[SIZES], tall_h[SIZES];
    uint16_t tall_at[SIZES];
    uint8_t low_w[SIZES], low_h[SIZES];
    uint16_t low_at[SIZES];
    uint8_t rest[512 - 160 - 8 * SIZES];
} stage_t;
_Static_assert(sizeof(stage_t) == 512, "stage_t must match gen_art.py");

extern stage_t info;                     /* this stage */
extern int16_t t_curve[256], t_grade[256]; /* by the low byte of a segment: 8.8 */
extern uint8_t t_item[256];
extern uint8_t stage, round_;            /* stage 0-5; round 0-6 */
extern uint16_t gen;                     /* the next segment to make */
extern uint16_t gate_at;                 /* the next gate's segment */
extern uint8_t gate_was;                 /* and the last one's */
extern uint8_t hill_dn;                  /* lines the mountains have sunk */
extern uint8_t far_k;                    /* the first corner that isn't there */

void stage_load(void);                   /* all of stage, on a blank screen, and the road's start */
void seg_make(void);
void load_step(void);                    /* the next stage comes in while we drive; once a picture */
int8_t ease(int8_t to, int8_t from, uint8_t by);

/* ---- a player (game.c) ---- */

typedef struct
{
    int8_t steer;    /* -64 to 64, + right */
    uint16_t speed;  /* 1/65536 segment a frame: 12288 is the top */
    uint32_t pos;    /* 16.16 segments */
    int32_t px;      /* place on the road, 24.8 pixels, + right */
    int16_t vx;      /* what the last step added */
    int16_t pitch;   /* the camera's, as t_grade */
    uint16_t scroll; /* the mountains, 8.8 */
    uint8_t crash;   /* frames left of a crash */
    uint8_t hurt;    /* steps until the gas works again */
    uint8_t lastseg;
    bool offr, skid, autop, crleft;
    bool gas, brake;
    uint8_t tyres;   /* what they sound like: a loop of sfx.h's, or 0 */
    uint16_t time;   /* in a race for two: when we came through the gate, in steps, or 0 */
} player_t;

extern player_t me, other; /* whose turn it is, and in a race for two, the other one */
extern uint8_t who;        /* 0 or 1: me */
void swap_me(void);        /* and the traffic's distances are from the new me */
void swap_only(void);      /* they stay as they were: for a look at the other player */

#define VMAX 48
#define SPEED_HI(p) ((uint8_t)((p).speed >> 8))
#define SEG(p) ((uint16_t)((p).pos >> 16))
#define PX(p) ((int16_t)((p).px >> 8))
#define CRASHED 190 /* frames a crash takes */
#define HURT 24     /* steps without the gas after a bump */

/* ---- traffic (game.c) ---- */

#define NCAR 17 /* six to nine for one player; for two, six to eight around each and the other player's car */
#define SEGS(n) ((int32_t)(n) << 16)
#define GONE 0x7000 /* so far behind us, a car is out of sight */
typedef struct
{
    int32_t ahead[NCAR];  /* 16.16 segments from me */
    uint16_t speed[NCAR]; /* as ours */
    int8_t x[NCAR], to[NCAR];
    uint8_t kind[NCAR];   /* 1: a lorry. 128: the other colour */
    bool past[NCAR];      /* for two players: it's not on the road */
} cars_t;
extern cars_t cars;
extern uint8_t car_hi;         /* the last of them: for two, the other player */
void cars_mine(void);          /* sets that */

enum { ST_TITLE, ST_COUNT, ST_RACE, ST_OVER, ST_ENTRY, ST_PAUSE, ST_WAIT, ST_READY, ST_DUEL, ST_HOME };
extern uint8_t state;
extern uint16_t st_t; /* frames in it */
extern bool two;      /* a screen for each of two players */
extern bool versus;   /* and the second is the computer: all the controls are player 1's */
void set_state(uint8_t s);

void drive(void);
void traffic(void);
void traffic_two(void);    /* a step for all of it, before the players' */
void traffic_two_start(void);
void car_new(uint8_t i);
uint8_t gap(int8_t x); /* from us to there, across the road */
void bot(void);       /* the tests' driver */
void tyres(void);     /* plays the louder of the players' */
void bumped(uint8_t speed_hi);
int16_t push(void);  /* how far the bend moves us in a step, 1/256 pixel, if the tyres hold: that's to GRIP */
#define GRIP 256
void game_init(void);
void title_enter(void);
void pause_text(uint8_t row, const char *go);
void game_step(void);
extern uint8_t rng_u8(void);

/* two.c */
extern uint8_t ai_cap; /* how fast the computer's car cares to go */
extern bool ai_waits;  /* it eases off when it leads */
void wait_enter(bool computer);
void bot_well(uint8_t how);
void two_step(void);
extern uint16_t race_t; /* steps since GO */
void rival(void); /* the other player's car, as the last of our traffic */

/* ---- multiplying (core.s) ---- */

void mul_init(void);
void math_init(void);
int32_t mul(int16_t a, uint16_t b);
uint32_t mulu(uint16_t a, uint16_t b);

/* ---- the picture (road.c, things.c, gfx.c) ---- */

typedef struct
{
    int16_t x[KMAX + 4], n[KMAX + 4]; /* the corners: sideways, and below the eye, both to be divided by the distance */
    int16_t v[KMAX + 4];              /* on the screen: middle */
    uint8_t w[KMAX + 4];              /* half width; 0: not there */
    uint8_t r[KMAX + 4], clip[KMAX + 4]; /* line from the bottom, and the first in view there */
    uint8_t item[KMAX + 4];
} corners_t;
extern corners_t pt;
extern uint8_t ground;   /* the first line above the road's end */
extern uint8_t fark;     /* the first of the far corners, two segments apart */
extern uint8_t kmax;     /* corners seen */
extern uint8_t line0;    /* the first of our lines */
extern uint8_t nlines;   /* how many we have */
extern int16_t base_y;   /* and the bottom one's place on the screen */
extern uint8_t horizon;  /* where a level road ends, in lines from the bottom */
extern uint16_t inv[1024]; /* 65536 / z by 1/256: 256 to 1023. For two players, 2/3 of it */
uint16_t inverse(uint16_t z);
extern int32_t cam_pos_frac;

void road_scale(void);   /* the tables, for one player or two */
void road_haze(void);    /* after a change of stage */
void road(void);
void hills(void);
void things(void);
void us(void);

void gfx_init(void);
void gfx_off(void);
void gfx_mode(void);     /* the screen for one player or two */
void gfx_picture(bool half); /* draws the next one; half: half a step on */
void gfx_show(void);     /* and shows it: right after a vsync */
void gfx_sky(void);      /* the stage's colours, after a change of palette */
void gfx_digits(uint8_t n, bool low);
void gfx_speed(uint8_t n);
void gfx_logo(bool on);
extern uint16_t pal_at;  /* the stage's palettes, in XRAM */
extern bool sky_new;     /* they've changed: gfx_show() is to change the sky's */
extern int8_t tall_pal;  /* from them to the tall scenery's: it's the next stage's already, before a gate */
extern uint8_t pic_w[PIC_COMMON + 2 * SIZES], pic_h[PIC_COMMON + 2 * SIZES];
extern uint16_t pic_at[PIC_COMMON + 2 * SIZES];
#define PIC_TALL PIC_COMMON
#define PIC_LOW (PIC_COMMON + SIZES)
extern uint8_t size_of[WIDTH_MAX + 1];
void sprite(uint8_t pic, int16_t x, int16_t row, uint8_t clip, int8_t pal, bool flip);

/* ---- the text (hud.c) ---- */

/* tools/lettering.py has them: those under C_WHITE are panels' */
enum { C_NONE, C_TOP, C_ROW1, C_ROW2, C_BASE, C_CAP_TOP, C_CAP_END, C_PILL, C_WHITE, C_YELLOW, C_RED, C_CYAN, C_GREEN, C_GREY, C_TROUGH, C_TROUGH_END };
void text_clear(void);
void text_rows_clear(uint8_t row, uint8_t rows);
void text_panel(uint8_t row, uint8_t rows, uint8_t col, uint8_t w);
void text_put(uint8_t row, uint8_t col, const char *s, uint8_t colour);
void text_mid(uint8_t row, const char *s, uint8_t colour); /* these three on a panel */
void text_num(uint8_t row, uint8_t col, uint16_t v, uint8_t digits, char pad, uint8_t colour);
void text_char(uint8_t row, uint8_t col, char c, uint8_t colour);
void hud_start(void);
void hud_stage(void);
void hud_step(void);
void hud_pass(uint16_t tens, bool close, uint8_t chain);
void hud_two(void);
void hud_two_start(uint8_t p, const char *name, uint8_t wins);

/* Big letters, in one of two places: for one player one above the other, for two in their halves. As tools/lettering.py has them */
enum { BANNER_3, BANNER_2, BANNER_1, BANNER_GO, BANNER_EXTRA, BANNER_UP, BANNER_HIGH, BANNER_PAUSED, BANNER_WIN, BANNER_LOSE, BANNER_MATCH_WON, BANNER_MATCH_LOST, BANNER_STAGES };
#define BANNER_STAY 255
#define BANNER_OFF 1000
void banner(uint8_t slot, uint8_t id, uint8_t frames);
void banner_off(void);
bool banner_on(uint8_t slot);
void banner_update(uint8_t frames);
void gfx_banner(uint8_t slot, int16_t x); /* so far from its place */
extern uint8_t msg_t;

/* ---- the score (save.c, game.c) ---- */

#define SCORES 5
typedef struct
{
    uint16_t magic;
    uint16_t score[SCORES]; /* in tens */
    char name[SCORES][4];
    uint8_t sum;
} save_t;
extern save_t saved[2];         /* NORMAL's and HARD's. 1.0 had only the first, and still reads that */
extern uint8_t hard;            /* one player's level: it starts with the second round's traffic and clock */
extern uint16_t score;
extern uint8_t timer;
void save_load(void);
void save_store(void);

/* For the tests */
extern volatile uint8_t debug_stage, debug_bot;
extern uint16_t late, pictures;
extern volatile uint8_t skyline[2];

#endif
