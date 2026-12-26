/*
 * Two players, one above the other: a race to the gate, the best of three. The first through it wins, or the first to be LEAD
 * segments ahead. Each has traffic of their own, and sees the other's car. The computer drives the second, if that's what was chosen.
 */
#include <string.h>
#include "engine.h"
#include "game.h"
#include "input.h"
#include "music.h"
#include "sfx.h"

#define MATCH 2     /* races won, and it's over */
#define LEAD 200    /* the road's memory is 256 segments, 28 of them ahead of whoever leads */
#define ALONG 0x5000 /* how near is alongside */

#define AI_PACE 41  /* level with the other */
#define AI_EASE 9   /* how much slower at most, when it's ahead: by 1 for 2 segments */
#define AI_PUSH 5   /* and faster, behind: by 1 for 4 */
#define AI_LOOK 14  /* steps between looks, and up to 16 more */
#define AI_SEES 3   /* segments */

uint8_t ai_cap;
static uint8_t ai_lane, ai_t;
static uint8_t wins[2], ready[2];
static bool beside[2];
static int8_t shove[2];

static const int8_t lanes[3] = {-62, 0, 62};

static void stars(void)
{
    hud_two_start(0, "PLAYER 1", wins[0]);
    hud_two_start(1, versus ? "COMPUTER" : "PLAYER 2", wins[1]);
}

static void huds(void)
{
    text_clear();
    stars();
}

/* The other player's car, as the last of ours */
void rival(void)
{
    uint8_t i = car_hi;
    int32_t d = (int32_t)(other.pos - me.pos);
    if (d > (int32_t)100 << 16)
        d = (int32_t)100 << 16;
    if (d < -((int32_t)100 << 16))
        d = -((int32_t)100 << 16);
    cars.ahead[i] = d;
    int16_t x = PX(other);
    cars.x[i] = cars.to[i] = (int8_t)(x > 126 ? 126 : x < -126 ? -126 : x);
    cars.speed[i] = other.speed;
    cars.kind[i] = 0;
    cars.past[i] = true;
}

/* ---- the computer's car: by the players' rules. It slows down for bends, bumps into what it doesn't see in time, and can be shoved ---- */

static bool clear(uint8_t lane)
{
    for (uint8_t i = car_lo; i <= car_hi; i++) {
        if ((uint8_t)(cars.ahead[i] >> 16) >= AI_SEES || cars.ahead[i] < 0)
            continue;
        int16_t d = cars.x[i] - lanes[lane];
        if (d > -40 && d < 40)
            return false;
    }
    return true;
}

static void ai(void)
{
    if (!me.autop || state != ST_DUEL)
        return;
    int16_t lead = (int16_t)(SEG(me) - SEG(other));
    if (lead >= 0) {
        lead >>= 1;
        ai_cap = AI_PACE - (lead > AI_EASE ? AI_EASE : (uint8_t)lead);
    } else {
        lead = -lead >> 2;
        ai_cap = AI_PACE + (lead > AI_PUSH ? AI_PUSH : (uint8_t)lead);
    }
    int8_t c = (int8_t)(t_curve[(uint8_t)(me.lastseg + 3)] >> 8); /* the bend that's coming */
    if (c < 0)
        c = -c;
    uint8_t cap = VMAX - ((c >> 1) + (c >> 3));
    if (cap < ai_cap)
        ai_cap = cap;

    if (!--ai_t) {              /* something in the way? It looks now and then only */
        ai_t = AI_LOOK + (rng_u8() & 15);
        if (!clear(ai_lane)) {
            uint8_t to = 1;
            if (ai_lane == 1) {
                to = rng_u8() & 2;
                if (!clear(to))
                    to ^= 2;
            }
            if (clear(to))
                ai_lane = to;
        }
    }
    int16_t d = lanes[ai_lane] - PX(me); /* that way, 2 pixels a step at most */
    int8_t by = d > 2 ? 2 : d < -2 ? -2 : (int8_t)d;
    if (me.crash)
        by = 0;
    me.px += (int16_t)by * 256;
    me.steer = (int8_t)(by * 8 + c);
    me.skid = false;
}

/* ---- the other player's car. From behind it's a bump, as any other. Side by side they shove each other across the road, and who's
 * steering into the other shoves harder. What tells them apart is whether we were beside it already when we touched ---- */

static int8_t kick(int8_t toward) /* how hard, for a wheel turned that far towards the other: 3 to 10 */
{
    return (int8_t)(3 + ((toward > 0 ? toward : 0) >> 4) + ((toward > 0 ? toward : 0) >> 5));
}

static void meet(void)
{
    rival();
    if (state != ST_DUEL || me.crash || other.crash) { /* (a wreck can be driven through) */
        shove[who] = 0;
        beside[who] = false;
        return;
    }
    if (shove[who]) {           /* pushed: it goes on for some steps, less and less */
        me.px += (int16_t)shove[who] * 256;
        shove[who] += shove[who] > 0 ? -1 : 1;
    }
    int32_t d = cars.ahead[car_hi];
    if (d >= ALONG || d <= -(int32_t)ALONG) {
        beside[who] = false;
        return;
    }
    if (gap(cars.x[car_hi]) >= 32) {
        beside[who] = true;
        return;
    }
    if (beside[who]) {
        if (shove[who])         /* one at a time */
            return;
        bool right = cars.x[car_hi] >= PX(me); /* it's on our right */
        int8_t ours = kick(right ? me.steer : -me.steer), theirs = kick(right ? -other.steer : other.steer);
        shove[who ^ 1] = right ? ours : -ours;
        shove[who] = right ? -theirs : theirs;
        sfx_play(SFX_THUD, SFX_PRI_HIT);
        return;
    }
    /* it ran into us? That's for its own step */
    uint8_t v = (uint8_t)(other.speed >> 8);
    if (d < 0 || me.hurt || v < 10 || v > SPEED_HI(me)) /* nearly standing: through it, or whoever's behind could never get away */
        return;
    if (v == SPEED_HI(me)) {    /* no faster than it to speak of: nose to tail */
        if (me.speed > other.speed)
            me.speed -= 256;
        return;
    }
    bumped(v >> 1);             /* we lose half of its speed, and it gets a push */
    if (v + 6 < VMAX)
        other.speed += 6 << 8;
}

/* ---- */

/* Is this one through the gate? */
static void home(void)
{
    if (state != ST_DUEL)
        return;
    int16_t lead = (int16_t)(SEG(me) - SEG(other));
    if (SEG(me) < gate_at && lead < LEAD)
        return;
    wins[who]++;
    bool match = wins[who] == MATCH;
    stars();
    banner(who, match ? BANNER_MATCH_WON : BANNER_WIN, 220);
    banner(who ^ 1, match ? BANNER_MATCH_LOST : BANNER_LOSE, 220);
    sfx_play(SFX_GOAL, SFX_PRI_TOP);
    set_state(ST_HOME);
}

/* A step for each */
static void both(void)
{
    for (uint8_t i = 0; i < 2; i++) {
        if (!me.autop)
            input_drive(who);
        if (state != ST_READY) {
            ai();
            drive();
            traffic();
            meet();
            home();
        }
        swap_me();
    }
}

static void race_load(void)
{
    gfx_off();
    round_ = 0;
    memset(beside, 0, sizeof(beside));
    memset(shove, 0, sizeof(shove));
    ai_cap = 37;
    if (who)
        swap_me();
    stage_load();
    memset(&me, 0, sizeof(me));
    memset(&other, 0, sizeof(other));
    me.px = -((int32_t)36 << 8); /* side by side */
    other.px = (int32_t)36 << 8;
    cars_mine();
    for (uint8_t i = 0; i < NCAR; i++) {
        car_new(i);
        uint8_t k = i < SET ? i : i - SET;
        cars.ahead[i] = (int32_t)(6 + 2 * k) << 16 | (cars.ahead[i] & 0xFFFF); /* spread out, 2 apart */
    }
}

static void light(void)
{
    gfx_logo(false);
    if (state == ST_WAIT) {     /* the road, on both */
        banner(0, BANNER_STAGES + stage, BANNER_STAY);
        banner(1, BANNER_STAGES + stage, BANNER_STAY);
    }
    gfx_picture(false);
    gfx_mode();
    gfx_show();
}

static void wait_text(uint8_t p)
{
    uint8_t row = p ? 14 : 6;
    text_panel(row, 1, 1, 38);
    if (ready[p]) {
        text_put(row, 3, "READY!", C_GREEN);
    } else {
        text_put(row, 3, p ? "A, ENTER" : "A, SPACE", C_YELLOW);
        text_put(row, 12, "RACE", C_WHITE);
    }
    text_put(row, 19, "< >", C_CYAN);
    text_put(row, 23, "ROAD", C_WHITE);
    text_put(row, 30, "B", C_RED);
    text_put(row, 32, "TITLE", C_WHITE);
}

/* A road to look at, with its tune. A race begins when everybody's ready */
static void wait_stage(void)
{
    race_load();
    set_state(ST_WAIT);
    me.autop = other.autop = true;
    ready[0] = false;
    ready[1] = versus;
    huds();
    wait_text(0);
    wait_text(1);
    light();
    music_play(info.song);
}

void wait_enter(bool computer)
{
    gfx_off();
    two = true;
    versus = computer;
    road_scale();
    wins[0] = wins[1] = 0;
    stage = debug_stage % NUM_STAGES;
    music_stop();
    wait_stage();
}

static void next_road(int8_t by)
{
    stage = (uint8_t)(stage + NUM_STAGES + by) % NUM_STAGES;
    wait_stage();
}

static void s_wait(void)
{
    both();
    if (pressed(0, IN_LEFT) || pressed(1, IN_LEFT)) {
        next_road(-1);
    } else if (pressed(0, IN_RIGHT) || pressed(1, IN_RIGHT)) {
        next_road(1);
    } else if (pressed(0, IN_BACK) || pressed(1, IN_BACK)) {
        title_enter();
    } else if (st_t > 20) {
        for (uint8_t p = 0; p < 2; p++) {
            if (!ready[p] && pressed(p, IN_GO)) {
                ready[p] = true;
                wait_text(p);
                sfx_play(SFX_MOVE, SFX_PRI_LOW);
            }
        }
        if (!ready[0] || !ready[1])
            return;
        music_stop();
        race_load();
        set_state(ST_READY);
        huds();
        light();
        engine_start();
    }
}

/* 3, 2, 1 */
static void s_ready(void)
{
    if (st_t == 182) {
        banner(0, BANNER_GO, 40);
        banner(1, BANNER_GO, 40);
        other.autop = versus;
        ai_lane = 2;            /* it keeps to the side it starts on */
        ai_t = 30;
        music_play(info.song);
        sfx_play(SFX_GO, SFX_PRI_TOP);
        set_state(ST_DUEL);
    } else if (st_t % 60 == 2) {
        banner(0, BANNER_3 + st_t / 60, 34);
        banner(1, BANNER_3 + st_t / 60, 34);
        sfx_play(SFX_BEEP, SFX_PRI_EVENT);
    }
    both();
}

static void s_home(void)
{
    if (st_t == 120) {
        engine_stop();
        pause_text(6, "NEXT ROAD");
        pause_text(14, "NEXT ROAD");
    }
    if (st_t > 160 && (pressed(0, IN_BACK) || pressed(1, IN_BACK))) {
        title_enter();
        return;
    }
    if (st_t > 120 && (pressed(0, IN_GO) || pressed(1, IN_GO))) {
        if (wins[0] == MATCH || wins[1] == MATCH)
            wins[0] = wins[1] = 0;
        music_stop();
        next_road(1);
        return;
    }
    both();
}

void two_step(void)
{
    switch (state) {
    case ST_WAIT: s_wait(); break;
    case ST_READY: s_ready(); break;
    case ST_DUEL: both(); break;
    case ST_HOME: s_home(); break;
    }
}
