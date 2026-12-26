/*
 * The road, in perspective. It's straight between corners a segment apart. A corner's place is summed from curves and grades,
 * then divided by its distance, and the lines between two corners that show are stepped along by slopes begun at the middle of
 * their first line, so nothing jitters. On the Atari an AstroCart's math unit divides; here there's a table of 65536 / z.
 *
 * From the near end to the far one: a line is drawn once, by the nearest road that reaches it, and that's what puts a dip
 * behind a hill. A line isn't drawn as pixels: it's given the picture of a road of that width, a place for it, and a palette.
 */
#include <string.h>
#include "game.h"
#include "xram.h"

#define NEAR_W 192  /* half the road's width at the screen's bottom edge, for one player */
#define NEAR_N 104  /* the eye's height, as corners_t's n */

corners_t pt;
uint8_t fark, kmax, line0, nlines, horizon;
int16_t base_y;

/* What rows() and send_lines() want (core.s), by the line and by the picture */
__attribute__((aligned(256))) uint8_t line_img[256], line_xl[256], line_xh[256], line_pal[256];
uint8_t w_img[256], w_mid_lo[256], w_mid_hi[256], w_dist[256], w_fade[256];
static uint8_t fades[2][WIDTH_MAX + 1]; /* w_fade when it's clear, and in fog */
uint8_t img_at_lo[128], img_at_hi[128], img_w_lo[128], img_w_hi[128];
uint8_t size_of[WIDTH_MAX + 1];

extern uint8_t sqr_lo[512], sqr_hi[512], nsq_lo[512], nsq_hi[512];
extern uint8_t rv[3], rsv[3], rphase, rn;
extern uint16_t rw, rsw;
void rows(uint8_t first);

#define IMG_FAR ROAD_IMAGES
#define PAL_FAR (FADES * 16)
#define PAL_NONE (PAL_FAR + 8)

uint16_t inv[1024], recip[1024];

/* 65536 / z, for 8.8 z over 1 */
static uint16_t look(const uint16_t *t, uint16_t z)
{
    uint8_t s = 0;
    while (z >= 1024) {
        z >>= 1;
        s++;
    }
    uint16_t v = t[z];
    while (s--)
        v >>= 1;
    return v;
}

uint16_t inverse(uint16_t z)
{
    return look(inv, z);
}

void math_init(void)
{
    mul_init();
    uint32_t sq = 0;
    for (uint16_t n = 0; n < 512; n++) {
        uint16_t f = (uint16_t)(sq >> 2);
        sqr_lo[n] = (uint8_t)f;
        sqr_hi[n] = (uint8_t)(f >> 8);
        if (n < 256) {
            nsq_lo[255 + n] = nsq_lo[255 - n] = (uint8_t)f;
            nsq_hi[255 + n] = nsq_hi[255 - n] = (uint8_t)(f >> 8);
        }
        sq += 2 * n + 1;
    }
    recip[256] = 0xFFFF;
    for (uint16_t z = 257; z < 1024; z++)
        recip[z] = (uint16_t)(0x1000000ul / z);

    for (uint8_t i = 0; i < ROAD_IMAGES; i++) {
        uint16_t a = XRAM_ROAD + road_at[i];
        img_at_lo[i] = (uint8_t)a;
        img_at_hi[i] = (uint8_t)(a >> 8);
        img_w_lo[i] = (uint8_t)road_w[i];
        img_w_hi[i] = (uint8_t)(road_w[i] >> 8);
    }
    for (uint8_t i = 0; i < FAR_ROWS; i++) {
        uint16_t a = XRAM_FAR + (uint16_t)i * (FAR_W / 4);
        img_at_lo[IMG_FAR + i] = (uint8_t)a;
        img_at_hi[IMG_FAR + i] = (uint8_t)(a >> 8);
        img_w_lo[IMG_FAR + i] = (uint8_t)FAR_W;
        img_w_hi[IMG_FAR + i] = (uint8_t)(FAR_W >> 8);
    }
    uint8_t i = 0, s = SIZES - 1;
    for (uint8_t w = 0; w <= WIDTH_MAX; w++) {
        while (i + 1 < ROAD_IMAGES && road_half[i + 1] - w <= w - road_half[i])
            i++;
        w_img[w] = i;
        uint16_t m = road_w[i] / 2;
        w_mid_lo[w] = (uint8_t)m;
        w_mid_hi[w] = (uint8_t)(m >> 8);
        /* the size whose road is nearest: halfway, going by the ratio, is about where the sum is */
        while (s && (uint16_t)w * w > (uint16_t)size_for[s] * size_for[s - 1])
            s--;
        size_of[w] = s;
    }
}

void road_scale(void)
{
    /* Two players' roads are 2/3 as big, all round */
    kmax = two ? CARSEE : KMAX; /* nearer costs less time than the last part takes, and the cars go no further */
    nlines = two ? 88 : 144;
    horizon = two ? NEAR_N * 2 / 3 : NEAR_N;
    for (uint16_t z = 256; z < 1024; z++)
        inv[z] = two ? (uint16_t)(mulu(recip[z], 43691u) >> 16) : recip[z];
    uint16_t near = two ? NEAR_W * 2 / 3 : NEAR_W;
    for (uint8_t w = 0; w <= WIDTH_MAX; w++) {
        uint16_t z = w > 6 ? (uint16_t)(((uint32_t)near << 8) / w) : 32 * 256;
        w_dist[w] = (uint8_t)(z >> 2); /* 64 to the segment */
        for (uint8_t i = 0; i < 2; i++) {
            uint8_t f = FADES - 1;
            while (z < fade_z[i][f])
                f--;
            fades[i][w] = (uint8_t)(f << 4);
        }
    }
}

/* The haze for this stage: its palettes go with it */
void road_haze(void)
{
    memcpy(w_fade, fades[info.sight < CLEAR], sizeof(fades[0]));
}

/* ---------------------------------------------------------------- a stretch */

uint8_t ground;
volatile uint8_t skyline[2];              /* where it came to, for the tests (1: the upper of two): ground is counting up while road() is at work */
#define cur ground             /* the next line, from the bottom */
static int32_t va, vb;         /* the near end's middle, and the far end's: 16.8 */
static uint16_t wa, wb, ra, rb; /* half width, and line: 8.8 */

/* The lines from cur to the one rb is in */
static void stretch(void)
{
    uint8_t n = (uint8_t)((rb >> 8) - cur);
    int32_t s = 0;
    uint16_t sw = 0;
    if (n == 1) {              /* only one: the far end will do */
        va = vb;
        wa = wb;
    } else {
        uint16_t d = look(recip, rb - ra);
        int16_t dv = (int16_t)((vb - va) >> 3);
        s = mul(dv, d) >> 13;
        sw = (uint16_t)(mulu(wa - wb, d) >> 16);
        /* to the middle of the first line */
        uint16_t on = (uint16_t)((uint16_t)(cur + 1) << 8) - ra;
        va += mul((int16_t)(s >> 2), on) >> 6;
        wa -= (uint16_t)(mulu(sw, on) >> 8);
    }
    rv[0] = (uint8_t)va;
    rv[1] = (uint8_t)(va >> 8);
    rv[2] = (uint8_t)(va >> 16);
    rsv[0] = (uint8_t)s;
    rsv[1] = (uint8_t)(s >> 8);
    rsv[2] = (uint8_t)(s >> 16);
    rw = wa;
    rsw = sw;
    rn = n;
    rows(line0 + cur);
    cur += n;
}

/* The road ends at a distance that stays the same, part of the way to a corner. If it ended at the corner, that would come down the
 * screen towards us and jump back up at the next one, with the hills on top of it: a line or three, and in the fog up to six */
static NOINLINE void road_end(int32_t xa, int32_t nu, uint16_t z)
{
    static uint16_t at, iz;
    static uint8_t was;
    if (z != at || was != two) { /* it's nearly always the same */
        at = z;
        was = two;
        iz = look(inv, z);
    }
    int32_t r = ((int32_t)horizon << 8) + 0x80 - (mul((int16_t)(nu >> 8), iz) >> 8);
    uint8_t top = nlines - FAR_ROWS / 2;
    if (r < ((int32_t)cur + 1) << 8)
        return;
    rb = r >= (int32_t)top << 8 ? (uint16_t)top << 8 : (uint16_t)r;
    if ((uint8_t)(rb >> 8) <= cur)
        return;
    wb = (iz >> 1) + (iz >> 2);
    vb = (mul((int16_t)(xa >> 8), iz) >> 8) + ((int32_t)160 << 8);
    uint8_t w = (uint8_t)(wb >> 8);
    int16_t out = w + (w >> 3) + 4, v = (int16_t)(vb >> 8);
    if (v < -out || v > 320 + out)
        vb = (int32_t)(v < 0 ? -out : 320 + out) << 8;
    stretch();
}

/* ---------------------------------------------------------------- */

void road(void)
{
    uint8_t f = (uint8_t)(me.pos >> 8);
    uint8_t vx = (uint8_t)SEG(me), kk;
    rphase = (uint8_t)(me.pos >> 10);

    /* the camera goes three quarters of the way with the car */
    int32_t xa = -(me.px + (me.px >> 1));
    int32_t nu = (int32_t)NEAR_N << 8;
    int32_t sl;
    pt.x[0] = (int16_t)(xa >> 8);
    pt.n[0] = NEAR_N;
    pt.w[0] = pt.item[0] = pt.clip[0] = 0;

    va = two ? (xa * 2) / 3 : xa;
    va += (int32_t)160 << 8;
    wa = (two ? NEAR_W * 2 / 3 : NEAR_W) << 8;
    ra = 0x80;
    cur = 0;
    fark = 255;

    /* From the bottom edge to the first corner. We've turned f / 256 of the way through the one we're at already */
    uint16_t g1 = 256 - f;
    sl = -(mul(t_curve[(uint8_t)(vx + 1)], f) >> 8);
    xa += mul((int16_t)sl, g1) >> 8;
    nu += mul(me.pitch - t_grade[vx], g1) >> 8;
    uint16_t z = 256 + g1;
    vx++;
    kk = 1;
    uint16_t end = far_k < kmax ? ((uint16_t)far_k << 8) + 128 : (uint16_t)kmax << 8; /* the fog's whole there: FOG_Z in gen_art.py */
    uint8_t last = (uint8_t)((uint16_t)(end + f - 1) >> 8); /* the first corner that's as far as that: its z is 256 * (kk + 1) - f */

    for (;;) {
        int16_t xi = (int16_t)(xa >> 8), ni = (int16_t)(nu >> 8);
        pt.x[kk] = xi;
        pt.n[kk] = ni;
        pt.w[kk] = 0;
        pt.clip[kk] = cur;
        bool shows = true;
        if (kk >= 6) {          /* from the sixth on, the next even one is where the far part begins */
            if (kk < fark) {
                if (!(vx & 1)) {
                    fark = kk;
                    sl <<= 1;   /* two segments at a time from here */
                }
            } else if (kk > fark && kk >= 12 && (!(vx & 2) || kk + 4 >= last)) {
                shows = false;  /* and far off, only every other one of those shows, and not the last two: the end's within a line of them */
            }
        }
        if (shows) {
            uint16_t iz = look(inv, z);
            int32_t r = ((int32_t)horizon << 8) + 0x80 - (mul(ni, iz) >> 8);
            if (r >= ((int32_t)cur + 1) << 8) {
                uint8_t top = nlines - FAR_ROWS / 2;
                rb = r >= (int32_t)top << 8 ? (uint16_t)top << 8 : (uint16_t)r;
                if ((uint8_t)(rb >> 8) > cur) {
                    wb = (iz >> 1) + (iz >> 2); /* 192 of them */
                    vb = (mul(xi, iz) >> 8) + ((int32_t)160 << 8);
                    /* a road off the screen's side is held just there */
                    uint8_t w = (uint8_t)(wb >> 8);
                    int16_t out = w + (w >> 3) + 4;
                    int16_t v = (int16_t)(vb >> 8);
                    if (v < -out || v > 320 + out) {
                        v = v < 0 ? -out : 320 + out;
                        vb = (int32_t)v << 8;
                    } else {
                        pt.item[kk] = t_item[vx];
                        pt.w[kk] = w;
                        pt.v[kk] = v;
                        pt.r[kk] = (uint8_t)(rb >> 8);
                    }
                    stretch();
                    va = vb;
                    wa = wb;
                    ra = rb;
                    pt.clip[kk] = cur;
                }
            }
        }
        if (kk < fark) {
            sl += t_curve[vx];
            xa += sl;
            nu += me.pitch - t_grade[vx];
            z += 256;
            vx++;
            kk++;
        } else {                /* two on: the bend and the grade are as they are here */
            sl += (int32_t)t_curve[vx] * 4;
            xa += sl;
            nu += (int32_t)(me.pitch - t_grade[vx]) * 2;
            z += 512;
            vx += 2;
            pt.w[kk + 1] = 0;
            kk += 2;
        }
        if (kk >= last)
            break;
    }
    /* back from this corner to the end: how much of the last step that is, and what it did */
    uint8_t two_on = kk > fark;
    uint16_t back = z - end;
    road_end(xa - (mul((int16_t)(sl >> 4), back) >> (4 + two_on)), nu - (mul(me.pitch - t_grade[(uint8_t)(vx - 1 - two_on)], back) >> 8), end);
    pt.x[kk] = (int16_t)(xa >> 8); /* for a car past the last */
    pt.n[kk] = (int16_t)(nu >> 8);
    pt.w[kk] = 0;
    pt.clip[kk] = cur;
}

/* The mountains on the lines above the ground, and nothing above them */
void hills(void)
{
    skyline[line0 != 0] = cur;
    uint8_t k = line0 + cur, end = line0 + nlines;
    int16_t x = -(int16_t)((me.scroll >> 7) & (FAR_W - 1));
    for (uint8_t i = FAR_ROWS; i > hill_dn && k < end; k++) {
        line_img[k] = IMG_FAR + --i - hill_dn;
        line_xl[k] = (uint8_t)x;
        line_xh[k] = (uint8_t)(x >> 8);
        line_pal[k] = PAL_FAR;
    }
    for (; k < end; k++) {
        line_img[k] = 0;
        line_pal[k] = PAL_NONE;
    }
}
