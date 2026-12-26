/* What's on the road and beside it, the farthest first. */
#include "game.h"
#include "xram.h"

#define VIEW2 106 /* for two players, how high the picture goes under the panels */
#define SMALL 21 /* half the road's width where scenery begins */

/* How much haze is on what's at a corner */
static uint8_t haze_of(uint8_t k)
{
    if (info.sight < CLEAR)
        return k < 2 ? 0 : k < 3 ? 1 : k < 5 ? 2 : 3;
    return k < 3 ? 0 : k < 5 ? 1 : k < 9 ? 2 : 3;
}

static uint8_t first[KMAX + 4], next[NCAR]; /* the cars past each corner, + 1 */

static void car_draw(uint8_t i, uint8_t kk)
{
    /* between which corners it is, and how far on */
    int32_t from = cars.ahead[i] + (uint16_t)me.pos;
    uint8_t a = kk, b = kk + 1;
    uint8_t t = (uint8_t)(from >> 8);
    if (kk > fark) {
        uint8_t odd = (kk - fark) & 1;
        a -= odd;
        t = (uint8_t)(t >> 1) | (uint8_t)(odd << 7);
        b = a + 2;
    } else if (kk == fark) {
        t >>= 1;
        b = a + 2;
    }
    int16_t x = pt.x[a] + (int16_t)(mul(pt.x[b] - pt.x[a], t) >> 8) + 2 * cars.x[i];
    int16_t n = pt.n[a] + (int16_t)(mul(pt.n[b] - pt.n[a], t) >> 8);
    uint8_t clip = pt.clip[a];

    int16_t ahead = (int16_t)(cars.ahead[i] >> 8); /* 8.8 */
    uint8_t lower = 0;
    uint16_t iz;
    if (ahead <= 0) {           /* it's off the bottom edge: the biggest there is, sliding down */
        lower = (uint8_t)(-ahead) >> 1;
        if (two)
            lower -= lower >> 2;
        iz = inv[257];
    } else {
        iz = inverse(256 + ahead);
    }
    int16_t r = horizon - (int16_t)((mul(n, iz) + 0x8000) >> 16) - lower;
    uint8_t w = (uint8_t)(((iz >> 1) + (iz >> 2)) >> 8);
    int16_t v = 160 + (int16_t)(mul(x, iz) >> 16);

    /* the line it's on may be a little lower than the hill's top */
    if (r >= 0 && clip > r && clip - r < 6)
        clip = (uint8_t)r;

    uint8_t kind = cars.kind[i], pic = size_of[w];
    int8_t pal;
    if (two && i == car_hi) {
        pal = who ? PAL_CAR_RED : PAL_CAR_A;
    } else if (kind & 1) {
        pic += PIC_TRUCK;
        pal = (kind & 128) || two ? PAL_TRUCK_B : PAL_TRUCK_A;
    } else {
        pal = (kind & 128) || two ? PAL_CAR_B : PAL_CAR_A;
    }
    sprite(pic, v, r, clip, pal + haze_of(kk), false);
}

static void bucket(void)
{
    for (uint8_t k = 0; k <= kmax + 1; k++)
        first[k] = 0;
    for (uint8_t i = car_lo; i <= car_hi; i++) {
        int32_t from = cars.ahead[i] + (uint16_t)me.pos;
        int16_t ahead = (int16_t)(cars.ahead[i] >> 8), k = (int16_t)(from >> 16);
        if (ahead <= -112)      /* behind the screen's edge, out of sight */
            continue;
        if (k < 0)
            k = 0;
        if (k >= CARSEE || k + HIDE >= far_k)
            continue;
        next[i] = first[k];
        first[k] = i + 1;
    }
}

/*
 * The gate: an arch over the road, from pieces that come in a few sizes and are put where they belong to the pixel, so that it grows
 * smoothly. The poles are the same all the way up, so their pieces may overlap. The beam is laid from both ends to the middle, and
 * the sign hides where that doesn't fit.
 */
static void arch(uint8_t kk, uint8_t pal)
{
    static const uint8_t pole_of[SIZES] = {0, 0, 1, 1, 1, 2, 2, 2, 2, 2, 2}, beam_of[SIZES] = {0, 1, 1, 2, 3, 4, 4, 5, 5, 5, 5};
    uint8_t w = pt.w[kk], clip = pt.clip[kk], size = size_of[w];
    int16_t v = pt.v[kk], r = pt.r[kk];
    int16_t out = w + (w >> 2) + (w >> 3) + (w >> 5), top = r + w + (w >> 2) + (w >> 4);
    uint8_t beam = PIC_BEAM + beam_of[size], pole = PIC_POLE + pole_of[size], sign = PIC_GOAL + beam_of[size];
    uint8_t bw = pic_w[beam], bh = pic_h[beam], ph = pic_h[pole];
    int16_t pole_top = top - (bh >> 1);
    if (two && pole_top > VIEW2) /* not into the other player's picture */
        pole_top = VIEW2;

    if (clip < r)
        clip = (uint8_t)r;
    for (int16_t at = pole_top - ph;; at -= ph) {
        if (at < r && pole_top - r >= ph)
            at = r;             /* the last stands on the ground */
        sprite(pole, v - out, at, clip, pal, false);
        sprite(pole, v + out, at, clip, pal, true);
        if (at <= r)
            break;
    }
    if (two && top > VIEW2)
        return;
    for (int16_t x = out + (pic_w[pole] >> 1) - (bw >> 1); x > -(int16_t)(bw >> 2); x -= bw) {
        sprite(beam, v - x, top - bh, clip, pal, false);
        sprite(beam, v + x, top - bh, clip, pal, true);
    }
    sprite(sign, v, top - (bh >> 1) - (pic_h[sign] >> 1), clip, pal, false);
}

static void scenery(uint8_t kk)
{
    uint8_t w = pt.w[kk], item = pt.item[kk];
    if (w < SMALL || !item)
        return;
    uint8_t r = pt.r[kk], clip = pt.clip[kk];
    if (clip != r && w < 24)    /* its foot is behind a hill, and it's far: leave it */
        return;
    uint8_t pic = size_of[w];
    int8_t pal;
    bool flip = false;
    switch (item & 7) {
    case IT_TALL: pic += PIC_TALL; pal = PAL_TALL + tall_pal; break;
    case IT_LOW: pic += PIC_LOW; pal = PAL_LOW; break;
    case IT_CHEVL: pic += PIC_CHEV; pal = PAL_SIGN; flip = true; break;
    case IT_CHEVR: pic += PIC_CHEV; pal = PAL_SIGN; break;
    default: arch(kk, PAL_SIGN + haze_of(kk)); return;
    }
    pal += haze_of(kk);
    /* how far out: 1.4 half roads, or 2.4 */
    uint16_t out = w + (w >> 2) + (w >> 3) + (w >> 5);
    if (item & IT_FAR)
        out += w;
    if (item & IT_RIGHT)
        sprite(pic, pt.v[kk] + (int16_t)out, r, clip, pal, flip);
    if (item & IT_LEFT)
        sprite(pic, pt.v[kk] - (int16_t)out, r, clip, pal, flip || (item & 7) == IT_TALL);
}

/* Fog lies in banks where the road goes into it, and thinner ones nearer; they drift, and go round with the bends */
static void mist(void)
{
    static uint16_t drift;
    drift++;
    uint16_t far = (drift >> 4) - (me.scroll >> 7), near = (drift >> 3) - (me.scroll >> 6) + 40;
    for (uint8_t i = 0; i < 12; i++) {
        bool close = i >= 8;
        uint16_t at = close ? near + i * 128 : far + i * 64;
        int16_t x = (int16_t)(at & 511) - 96;
        int16_t row = ground - (close ? (two ? 14 : 20) + (i & 1) * 5 : 7 - (i & 1) * 3);
        sprite(PIC_MIST + (i & 1), x, row, 0, PAL_MIST, i & 2);
    }
}

void things(void)
{
    if (info.sight < CLEAR)
        mist();
    bucket();
    uint8_t kk = far_k < kmax ? far_k : kmax;
    do {
        for (uint8_t c = first[kk]; c; c = next[c - 1])
            car_draw(c - 1, kk);
        scenery(kk);
    } while (kk--);
}

/* Our car, its dust, a crash */
void us(void)
{
    extern uint8_t frame;
    /* where the camera isn't: a quarter of px, at 1.3 segments off */
    int16_t x = PX(me);
    x = (x >> 2) + (x >> 3);
    if (two)
        x -= x >> 2;
    x += 160;
    int16_t r = two ? 7 : 12;
    uint8_t v = SPEED_HI(me);
    if (v && me.offr && (frame & 2)) /* it shakes, off the road */
        r += 2;

    int8_t turn = 0;            /* -2 to 2 */
    if (me.crash) {             /* it spins until it stops */
        static const int8_t spin[4] = {-2, -1, 2, 1};
        turn = spin[(uint8_t)((v ? v : 8) >> 2) & 3];
    } else if (me.hurt) {       /* bumped, it wags its tail */
        turn = me.hurt & 4 ? 1 : 0;
    } else if (me.skid) {       /* sliding, its nose is right round into the bend */
        turn = t_curve[(uint8_t)(me.lastseg + 1)] < 0 ? -2 : 2;
    } else {
        int8_t s = me.steer;
        turn = s >= 38 ? 2 : s >= 14 ? 1 : s <= -38 ? -2 : s <= -14 ? -1 : 0;
    }
    uint8_t pic = PIC_US + (two ? 3 : 0) + (uint8_t)(turn < 0 ? -turn : turn);
    sprite(pic, x, r, 0, who ? PAL_US_BLUE : PAL_US, turn < 0);

    if (me.crash >= CRASHED - 40) {
        sprite(PIC_BOOM + (me.crash < CRASHED - 24), x, r + 2, 0, PAL_FX, false);
    } else if (me.crash || ((me.offr || me.skid || me.hurt) && v >= 6)) {
        int8_t side = two ? 18 : 27;
        sprite(PIC_DUST + two, x + (frame & 4 ? side : -side), r - 3, 0, PAL_FX, frame & 8);
    }
}
