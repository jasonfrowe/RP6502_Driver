/* A stage: loading it, and making its road ahead of us, a segment at a time. */
#include <fcntl.h>
#include <rp6502.h>
#include <string.h>
#include <unistd.h>
#include "game.h"
#include "music.h"
#include "sfx.h"
#include "xram.h"

stage_t info;
static stage_t next;             /* the one after the gate, as it comes in */
int16_t t_curve[256], t_grade[256];
uint8_t t_item[256];
int8_t tall_pal;
uint8_t stage, round_, gate_was, hill_dn, far_k;
uint16_t gen, gate_at;

static const uint8_t *script;    /* the sections: the next to be made */
static uint8_t script_i;
static uint8_t g_left, g_pat;
static int8_t g_c, g_g, g_tc, g_tg;

/* ---- the file, which is read in order: tables, palettes, tall scenery, mountains and sun, low scenery ---- */

static int fd = -1;
static uint16_t ld_dst, ld_left; /* what's being read */
static uint8_t job;

static void file_open(uint8_t n)
{
    static char path[] = "ROM:stage1.bin";
    path[9] = (char)('1' + n);
    if (fd >= 0)
        close(fd);
    fd = open(path, O_RDONLY);
}

static void file_close(void)
{
    if (fd >= 0)
        close(fd);
    fd = -1;
}

static void fetch(uint16_t at, uint16_t n)
{
    ld_dst = at;
    ld_left = n;
}

/* Some more of it; true when it's all there */
static bool fetched(uint16_t most)
{
    if (ld_left) {
        int got = read_xram(ld_dst, ld_left < most ? ld_left : most, fd);
        if (got <= 0) {
            ld_left = 0;
        } else {
            ld_dst += (uint16_t)got;
            ld_left -= (uint16_t)got;
        }
    }
    return !ld_left;
}

static void shapes(uint8_t pic, uint16_t base, const uint8_t *w, const uint8_t *h, const uint16_t *at)
{
    for (uint8_t i = 0; i < SIZES; i++) {
        pic_w[pic + i] = w[i];
        pic_h[pic + i] = h[i];
        pic_at[pic + i] = base + at[i];
    }
}

static void hide(uint8_t pic) /* it's about to be replaced */
{
    for (uint8_t i = 0; i < SIZES; i++)
        pic_h[pic + i] = 0;
}

static uint16_t other_pal(void)
{
    return pal_at == XRAM_PAL_A ? XRAM_PAL_B : XRAM_PAL_A;
}

void stage_load(void)
{
    file_open(stage);
    read(fd, &info, sizeof(info));
    fetch(pal_at, PAL_BYTES);
    while (!fetched(0x7000)) {}
    fetch(XRAM_TALL, TALL_BYTES + FAR_ROWS * FAR_W / 4 + ORB * ORB / 2 + LOW_BYTES);
    while (!fetched(0x7000)) {}
    file_close();
    shapes(PIC_TALL, XRAM_TALL, info.tall_w, info.tall_h, info.tall_at);
    shapes(PIC_LOW, XRAM_LOW, info.low_w, info.low_h, info.low_at);

    script = info.script;
    script_i = 4;               /* past the gate into it */
    gate_at = info.length;
    gate_was = 0;
    gen = 0;
    g_left = 0;
    g_c = g_g = 0;
    job = 0;
    tall_pal = 0;
    far_k = info.sight;
    hill_dn = 0;
    road_haze();
    for (uint8_t i = 0; i < KMAX + 4; i++)
        seg_make();
}

/*
 * load_step: the next stage comes in while we drive, a piece for each picture. What's replaced must be out of sight then, so each
 * job waits for a distance to the gate. (tools/stages.py keeps scenery away from it.)
 */
enum { J_ROAD, J_PAL, J_TALL, J_TALL2, J_SINK, J_FAR, J_GATE, J_RISE, J_LOW, J_LOW2 };

#define PIECE 384

void load_step(void)
{
    static const uint8_t job_at[] = {53, 255, 28, 255, 18, 255, 1, 255, 255, 255};
    if (far_k != info.sight)    /* fog comes in, and lifts */
        far_k += far_k < info.sight ? 1 : -1;
    if (state != ST_RACE)
        return;
    int16_t to_gate = (int16_t)(gate_at - SEG(me));
    if (to_gate >= job_at[job] && job_at[job] != 255)
        return;
    switch (job) {
    case J_ROAD:                /* the last stretch before the gate has been begun, so its list has been read */
        file_open(stage == NUM_STAGES - 1 ? 0 : stage + 1);
        read(fd, &next, sizeof(next));
        script = next.script;
        script_i = 0;
        fetch(other_pal(), PAL_BYTES);
        break;
    case J_PAL:
        if (!fetched(PIECE))
            return;
        break;
    case J_TALL:
        hide(PIC_TALL);
        fetch(XRAM_TALL, TALL_BYTES);
        break;
    case J_TALL2:
        if (!fetched(PIECE))
            return;
        tall_pal = (int8_t)((int16_t)(other_pal() - pal_at) / (int16_t)sizeof(palette_t));
        shapes(PIC_TALL, XRAM_TALL, next.tall_w, next.tall_h, next.tall_at);
        break;
    case J_SINK:
        if (hill_dn < FAR_ROWS) {
            hill_dn++;
            return;
        }
        fetch(XRAM_FAR, FAR_ROWS * FAR_W / 4 + ORB * ORB / 2);
        break;
    case J_FAR:
        if (!fetched(PIECE))
            return;
        break;
    case J_GATE: {              /* through it */
        info = next;
        script = info.script;
        pal_at = other_pal();
        tall_pal = 0;
        sky_new = true;
        road_haze();
        if (++stage == NUM_STAGES) {
            stage = 0;
            if (round_ < 6)
                round_++;
        }
        /* the next gate. Segments go on, but from the page this one is in */
        me.pos -= (uint32_t)(gate_at & 0xFF00) << 16;
        gen -= gate_at & 0xFF00;
        gate_was = (uint8_t)gate_at;
        gate_at = gate_was + 2 + info.length;
        /* 100 points for each second left, and more time. From the seventh stage, a second less at every other gate: a
         * quicker driver gets further, where a big step for each round stopped everybody in the same place. NORMAL gives
         * another second less at every gate, from the first; HARD starts with the second round's */
        score += (uint16_t)timer * 10;
        if (score < (uint16_t)timer * 10)
            score = 0xFFFF;
        int16_t t = timer + info.extra - (round_ ? round_ * 3 + stage / 2 - 2 : 0) - !hard;
        timer = t > 99 ? 99 : (uint8_t)t;
        hud_stage();
        banner(0, BANNER_STAGES + stage, 110);
        banner(1, BANNER_EXTRA, 110);
        sfx_play(SFX_GOAL, SFX_PRI_TOP);
        music_play(info.song);
        break;
    }
    case J_RISE:
        if (hill_dn) {
            hill_dn--;
            return;
        }
        hide(PIC_LOW);
        fetch(XRAM_LOW, LOW_BYTES);
        break;
    case J_LOW:
        if (!fetched(PIECE))
            return;
        break;
    default:
        file_close();
        shapes(PIC_LOW, XRAM_LOW, info.low_w, info.low_h, info.low_at);
        job = J_ROAD;
        return;
    }
    job++;
}

/* From one towards another, by at most so much */
int8_t ease(int8_t to, int8_t from, uint8_t by)
{
    int16_t d = to - from;
    if (d > by)
        return (int8_t)(from + by);
    if (d < -(int16_t)by)
        return (int8_t)(from - by);
    return to;
}

/* The next segment */
void seg_make(void)
{
    if (!g_left) {
        if (two && !script[script_i])
            script_i = 0;       /* no other stage comes: the finish, which starts each list, and this one again */
        const uint8_t *s = script + script_i;
        if (*s) {
            g_left = s[0];
            g_tc = (int8_t)s[1];
            g_tg = (int8_t)s[2];
            g_pat = s[3];
            script_i += 4;
        } else {
            g_left = 255;       /* past the end: straight on */
        }
    }
    g_left--;
    g_c = ease(g_tc, g_c, 14);
    g_g = ease(g_tg, g_g, 12);
    uint8_t i = (uint8_t)gen;
    t_curve[i] = (int16_t)(g_c * 64);
    t_grade[i] = (int16_t)(g_g * 64);
    t_item[i] = i & 1 ? 0 : patterns[(uint8_t)(g_pat | ((i >> 1) & 7))];
    gen++;
}
