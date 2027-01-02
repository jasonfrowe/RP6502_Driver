/*
 * The game. A step is two frames: 30 a second. The rules and the numbers are the Atari 7800's (7800Driver, src/game.asm), so the
 * roads, the clock and the traffic are as they were tuned there.
 */
#include <rp6502.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "game.h"
#include "input.h"
#include "music.h"
#include "sfx.h"

#define KERB 96
#define WALL 165 /* the shoulder's end */
#define FAR_AHEAD 24 /* segments: no traffic beyond */

player_t me, other;
uint8_t who;
cars_t cars;
uint8_t car_hi;
uint8_t state;
uint16_t st_t;
bool two, versus;
uint16_t score;
uint8_t timer;
static uint8_t tsub, chain, chain_t, swap, cstep;

static uint16_t rng_x = 0xACE1;

uint8_t rng_u8(void)
{
    rng_x ^= rng_x << 7;
    rng_x ^= rng_x >> 9;
    rng_x ^= rng_x << 8;
    return (uint8_t)rng_x;
}

void set_state(uint8_t s)
{
    state = s;
    st_t = 0;
}

void swap_only(void)
{
    uint8_t *a = (uint8_t *)&me, *b = (uint8_t *)&other;
    for (uint8_t i = 0; i < sizeof(me); i++) {
        uint8_t t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
    who ^= 1;
}

void swap_me(void)
{
    int32_t d = (int32_t)(me.pos - other.pos);
    if (d) {
        for (uint8_t i = 0; i < car_hi; i++) {
            if (!cars.past[i])
                cars.ahead[i] += d;
        }
    }
    swap_only();
}

/* One player has six cars to pass at first, and nine in the second round. For two there may be as many ahead of each, and the
 * other player's is one more */
void cars_mine(void)
{
    uint8_t n = round_ ? 8 : 5 + stage / 2;
    car_hi = two ? 2 * (n + 1) : n;
}

static uint8_t px_abs(void)
{
    int16_t p = PX(me);
    return (uint8_t)(p < 0 ? -p : p);
}

/* The effects of whoever's not us aren't on the title */
static void sound(uint8_t id, uint8_t pri)
{
    if (state != ST_TITLE && state != ST_WAIT)
        sfx_play(id, pri);
}

static void slower(uint16_t by)
{
    me.speed = me.speed > by ? me.speed - by : 0;
}

static void add(uint8_t tens)
{
    score = score > 0xFFFF - tens ? 0xFFFF : score + tens;
}

static void crash_now(void)
{
    if (me.crash)
        return;
    me.crash = CRASHED;
    me.skid = false;
    me.crleft = me.px < 0;
    chain = 0;
    sound(SFX_CRASH, SFX_PRI_TOP);
}

void bumped(uint8_t speed_hi)
{
    me.speed = (uint16_t)(speed_hi << 8 | (uint8_t)me.speed);
    me.hurt = HURT;
    if (!two)
        chain = 0;
    sound(SFX_THUD, SFX_PRI_HIT);
}

/* We've come to a corner. Is there something we'd hit? */
static void new_seg(void)
{
    me.lastseg = (uint8_t)SEG(me);
    if (me.autop && state != ST_DUEL)
        return;
    if (!two)
        add(2);
    uint8_t it = t_item[me.lastseg];
    if (!it || (it & IT_FAR) || px_abs() < 112)
        return;
    if (!(it & (me.px < 0 ? IT_LEFT : IT_RIGHT)))
        return;
    if ((it & 7) == IT_LOW)
        bumped(SPEED_HI(me) >> 1); /* something low: it only slows us */
    else
        crash_now();
}

/* A bend pushes out, by its curve and the speed squared; more than the tyres can hold, and they slide: nine times as far */
int16_t push(void)
{
    uint8_t v = SPEED_HI(me);
    uint8_t t = (uint8_t)((uint16_t)(mulu(v, (uint16_t)v * 8)) >> 8) >> 2;
    t += t >> 1;
    return (int16_t)(mul(t_curve[(uint8_t)(me.lastseg + 1)], t) >> 8);
}

static void bend(void)
{
    int16_t f = push();
    uint16_t size = (uint16_t)(f < 0 ? -f : f);
    me.skid = size >= GRIP;
    if (size >= GRIP * 3 / 4)   /* they complain before they let go */
        me.tyres = SFX_SCRUB;
    if (me.skid)
        size += (size - GRIP) * 8;
    if (f < 0)
        me.px += size;
    else
        me.px -= size;
}

/* The gas, the brake, or neither. (On its own as the compiler can't manage it in drive()) */
static NOINLINE void pedals(void)
{
    uint8_t v = SPEED_HI(me);
    bool gas = me.gas;
    if (state == ST_OVER || state == ST_ENTRY || state == ST_HOME || me.time) {
        slower(2 * 88);
        return;
    }
    if (me.brake) {
        slower(2 * 170);
        return;
    }
    if (me.autop && state != ST_DUEL) /* (in a race, the computer works the pedals as we do) */
        gas = !two || v < ai_cap;
    if (!gas) {
        slower(2 * 88);
        return;
    }
    me.speed += (uint16_t)(VMAX + 10 - v) * 2;
    if (me.speed > VMAX << 8)
        me.speed = VMAX << 8;
}

/* A step of our car. autop: it drives itself */
void drive(void)
{
    int32_t was = me.px;
    bool on_kerb = px_abs() >= KERB;
    me.tyres = 0;
    if (me.crash) {
        me.crash -= 2;
        slower((uint16_t)(180 + ((me.speed >> 3) & 0xFF00)));   /* sliding to a stop */
        if (!me.crash) {        /* back on the road, from a standstill */
            me.speed = 0;
            me.px = (int32_t)(me.crleft ? -50 : 50) << 8;
            was = me.px;
        }
    } else {
        if (me.hurt) {          /* bumped: the gas does nothing for a while. The wheel still does */
            me.hurt--;
        } else {
            pedals();
        }
        me.offr = px_abs() >= KERB + 8;
        if (me.offr && !me.skid && SPEED_HI(me) >= 18) /* sliding, nothing slows it: it goes on into what's there */
            slower(2 * 230);
        if (!me.autop || state == ST_DUEL) { /* (the computer has turned its wheel in ai(), and its tyres hold no better) */
            me.px += mul(me.steer, SPEED_HI(me)) >> 1;
            bend();
        } else {                /* it finds the middle by itself, and shows its wheel turned */
            me.skid = false;
            me.steer = (int8_t)(t_curve[(uint8_t)(me.lastseg + 1)] >> 6);
            me.px -= me.px / 64;
        }
    }
    /* what the tyres are doing */
    uint8_t v = SPEED_HI(me);
    if (me.crash)
        me.tyres = v >= 6 ? SFX_SQUEAL : 0;
    else if (me.offr && v >= 5)
        me.tyres = SFX_GRAVEL;
    else if (me.skid || (me.gas && !me.hurt && v && v < 9 && (state == ST_RACE || state == ST_DUEL))) /* sliding, or spinning on the line */
        me.tyres = SFX_SQUEAL;
    else if (me.brake && v >= 20)
        me.tyres = SFX_SCRUB;
    if (!on_kerb && px_abs() >= KERB && v >= 5)
        sound(SFX_KERB, SFX_PRI_LOW);

    if (PX(me) > WALL)
        me.px = (int32_t)WALL << 8;
    else if (PX(me) < -WALL)
        me.px = -((int32_t)WALL << 8);
    me.vx = (int16_t)(me.px - was);

    /* along the road */
    uint16_t seg = SEG(me);
    me.pos += (uint32_t)me.speed * 2;
    if (SEG(me) != seg) {
        /* only for whoever's in front */
        if (!two || (uint16_t)(gen - SEG(me)) < KMAX + 4)
            seg_make();
        new_seg();
    }
    /* the camera leans with the hill */
    me.pitch += (t_grade[(uint8_t)(SEG(me) + 2)] - me.pitch) >> 4;
    /* the mountains go round with the bends */
    me.scroll += (uint16_t)(mul(t_curve[(uint8_t)(me.lastseg + 1)], SPEED_HI(me)) >> 11);
}

void tyres(void)
{
    uint8_t t = two && !versus && other.tyres > me.tyres ? other.tyres : me.tyres;
    sfx_loop(state == ST_COUNT || state == ST_RACE || state == ST_OVER || state == ST_READY || state == ST_DUEL ? t : 0);
}

/* ---- traffic ---- */

static const int8_t lanes[3] = {-62, 0, 62};
static const uint8_t lane_v[3] = {27, 23, 19};

/* Car i, somewhere ahead: just out of sight */
NOINLINE void car_new(uint8_t i)
{
    uint8_t r, l;
    r = rng_u8();
    cars.ahead[i] = (int32_t)(15 + (r & 7)) << 16 | (uint16_t)rng_u8() << 8;
    cars.past[i] = false;
    do
        l = rng_u8() & 3;
    while (l == 3);
    cars.x[i] = cars.to[i] = lanes[l];
    cars.speed[i] = (uint16_t)(lane_v[l] + round_ + stage) << 8 | rng_u8();
    cars.kind[i] = (rng_u8() & 0x81);
    if (rng_u8() & 128)         /* a quarter are lorries */
        cars.kind[i] &= 0x80;
}

static uint8_t between(int8_t x, int16_t px)
{
    int16_t d = x - px;
    if (d < 0)
        d = -d;
    return d > 255 ? 255 : (uint8_t)d;
}

uint8_t gap(int8_t x)
{
    return between(x, PX(me));
}

/* Is there a car in the way of car i, in that lane? */
static NOINLINE bool room(uint8_t i, int8_t x)
{
    int16_t h = (int16_t)(cars.ahead[i] >> 16);
    for (uint8_t o = 0; o <= car_hi; o++) {
        if (o == i || cars.to[o] != x)
            continue;
        int16_t d = (int16_t)(cars.ahead[o] >> 16) - h;
        if (d >= -2 && d <= 2)
            return false;
    }
    return true;
}

/* Car i goes to the next lane, if there's room. From the middle one, it's likely to be that of who's behind it, at px */
static NOINLINE void change(uint8_t i, int16_t px)
{
    if (between(cars.x[i], px) < 30 && (rng_u8() & 128)) /* it's in their way: half of them get out of it */
        return;
    uint8_t to = 1;
    if (!cars.x[i]) {
        if (stage && (px >= 30 || px <= -30))
            to = px < 0 ? 0 : 2;
        else
            to = rng_u8() & 2;
    }
    int8_t x = lanes[to];
    /* near us, it doesn't come into our way: that wouldn't be fair */
    if (cars.ahead[i] < SEGS(4) && cars.ahead[i] > -SEGS(3) && gap(x) < 50)
        return;
    if (two) {
        int32_t b = cars.ahead[i] - (int32_t)(other.pos - me.pos);
        if (b < SEGS(4) && b > -SEGS(3) && between(x, PX(other)) < 50)
            return;
    }
    if (!room(i, x))
        return;
    cars.to[i] = x;
    cars.speed[i] = (uint16_t)(lane_v[to] + round_ + stage) << 8 | (uint8_t)cars.speed[i];
}

/* Car i, across the road to its lane; when it's there, and h segments ahead of who's behind it, at px, it may choose another */
static void across(uint8_t i, uint8_t h, int16_t px)
{
    int8_t d = cars.to[i] - cars.x[i], c = (int8_t)cstep;
    if (d)
        cars.x[i] += d > c ? c : d < -c ? -c : d;
    else if (h >= 2 && h < 14 && rng_u8() < swap)
        change(i, px);
}

/* Car i is right in front of us */
static void touch(uint8_t i)
{
    if (me.crash || (me.autop && state != ST_DUEL))
        return;
    if (gap(cars.x[i]) >= 40) /* (they're 48 wide: a scrape is let off) */
        return;
    uint8_t v = (uint8_t)(cars.speed[i] >> 8);
    if (v >= SPEED_HI(me))
        return;
    cars.ahead[i] = 0x5800;     /* into the back of it: we drop to half its speed, and it's pushed on */
    bumped(v >> 1);
}

/* 100 points, times the passes in a row; twice that if it was close */
static void passed(uint8_t i)
{
    if (two || me.crash || SPEED_HI(me) < 10)
        return;
    if (chain < 8)
        chain++;
    chain_t = 150;
    bool close = gap(cars.x[i]) < 60;
    uint8_t p = close ? 20 * chain : 10 * chain;
    add(p);
    if (!banner_on(0))          /* a stage's name is there */
        hud_pass(p, close, chain);
    sound(close ? SFX_CLOSE : SFX_OVERTAKE, SFX_PRI_LOW);
}

/* How much traffic there is, and how lively: the further we get, the more */
static void traffic_level(void)
{
    swap = (uint8_t)(24 + 12 * (stage + (round_ ? NUM_STAGES : 0)));
    cstep = (round_ ? 8 : 5 + stage / 2) / 2;
    cars_mine();
}

void traffic(void)
{
    if (two) {                  /* the cars have had their step: this is ours */
        for (uint8_t i = 0; i < car_hi; i++) {
            if (cars.past[i])
                continue;
            int32_t a = cars.ahead[i] -= (int32_t)me.speed * 2;
            if (a >= 0 && a < 0x5000)
                touch(i);
        }
        return;
    }
    if (chain_t && !(chain_t -= 2))
        chain = 0;
    traffic_level();
    for (uint8_t i = 0; i <= car_hi; i++) {
        int32_t a = cars.ahead[i] + ((int32_t)cars.speed[i] - me.speed) * 2;
        if (a >= SEGS(FAR_AHEAD)) /* it's leaving us behind: it waits, out of sight */
            a -= SEGS(1);
        cars.ahead[i] = a;
        if (a < 0) {
            if (!cars.past[i]) {
                cars.past[i] = true;
                if (!me.autop)
                    passed(i);
            }
            if (a < -GONE)      /* out of sight: it's somewhere ahead now */
                car_new(i);
            continue;
        }
        across(i, (uint8_t)(a >> 16), PX(me));
        if (a < 0x5000)
            touch(i);
    }
}

/*
 * Two players share the traffic. There's as much ahead of whoever leads as one player has, and what they pass is there for the
 * other. If that one's far behind, some is put on the road for them too. Cars come and go only where neither can see them: that's
 * from CARSEE segments ahead, and just behind.
 */
static void leave(uint8_t i)
{
    cars.past[i] = true;
    cars.ahead[i] = -SEGS(4096);
}

void traffic_two_start(void)
{
    cars_mine();
    for (uint8_t i = 0; i < NCAR; i++) {
        car_new(i);
        if (i < car_hi / 2)
            cars.ahead[i] = SEGS(6 + 2 * i) | (cars.ahead[i] & 0xFFFF); /* spread out, 2 apart */
        else
            leave(i);
    }
}

/* Where a player is across the road; or will be, when they're back on it after a crash */
static int16_t across_at(const player_t *p)
{
    if (p->crash && p->crash < 90)
        return p->crleft ? -50 : 50;
    return PX(*p);
}

/* A car that comes from behind, a segments ahead of a player, goes round them. If it can't, or not in time, it waits behind them, out
 * of sight: nobody's driven through. How far it goes back for that */
static int32_t go_round(uint8_t i, int32_t a, const player_t *p)
{
    int32_t gains = ((int32_t)cars.speed[i] - p->speed) * 2;
    if (a < -SEGS(7) || a >= SEGS(1) / 2 || (a >= 0 && a >= gains)) /* far behind, or in front already */
        return 0;
    int16_t px = across_at(p);
    if (gains > 0 && between(cars.to[i], px) < 48) {
        int8_t x = cars.to[i] ? 0 : px > 0 ? lanes[0] : lanes[2];
        if (between(x, px) >= 48 && room(i, x))
            cars.to[i] = x;
    }
    if (a <= -SEGS(1) / 2 || between(cars.x[i], px) >= 46)
        return 0;
    int32_t back = gains > 0 ? gains + 0x400 : 0;
    if (a - back > -0x1000)
        back = a + 0x1000;
    return back;
}

void traffic_two(void)
{
    traffic_level();
    int32_t apart = (int32_t)(other.pos - me.pos);
    uint8_t n = car_hi / 2, first = 0, second = 0, spare = NCAR;
    for (uint8_t i = 0; i < car_hi; i++) {
        if (cars.past[i]) {
            spare = i;
            continue;
        }
        int32_t a = cars.ahead[i] + (int32_t)cars.speed[i] * 2, b = a - apart; /* ahead of me, and of the other */
        if (a >= SEGS(FAR_AHEAD) && b >= SEGS(FAR_AHEAD)) { /* it's leaving both behind: it waits */
            a -= SEGS(1);
            b -= SEGS(1);
            if (cars.to[i] == lanes[0]) { /* in the fast lane, whoever leads might never catch it */
                cars.x[i] = cars.to[i] = lanes[1 + (i & 1)];
                cars.speed[i] = (uint16_t)(lane_v[1 + (i & 1)] + stage) << 8 | (uint8_t)cars.speed[i];
            }
        }
        int32_t back = go_round(i, a, &me) + go_round(i, b, &other);
        /* where nobody sees them, they come nearer, or those who take the bends no faster than the traffic would have the road to themselves */
        if ((a >= SEGS(CARSEE + 1) || a < -GONE) && (b >= SEGS(CARSEE + 1) || b < -GONE))
            back += 0x600;
        a -= back;
        b -= back;
        cars.ahead[i] = a;
        if ((a < -GONE || a >= SEGS(FAR_AHEAD)) && (b < -GONE || b >= SEGS(FAR_AHEAD))) {
            leave(i);
            continue;
        }
        bool lead = apart < 0;  /* I am in front */
        int32_t l = lead ? a : b, f = lead ? b : a;
        if (l >= 0)
            first++;
        if (f >= 0 && f < SEGS(FAR_AHEAD))
            second++;
        /* The computer eases off for a player who's behind, and would never catch these: where neither can see, they slow down for it */
        if (ai_waits && other.autop && b >= SEGS(CARSEE) && (a >= SEGS(CARSEE) || a < -GONE) && SPEED_HI(other) >= 28 && cars.speed[i] + (4 << 8) > other.speed)
            cars.speed[i] = other.speed - ((uint16_t)(6 + (i & 3)) << 8);
        /* who's right behind it? */
        if (l >= 0)
            across(i, (uint8_t)(l >> 16), lead ? PX(me) : PX(other));
        else
            across(i, f >= 0 ? (uint8_t)(f >> 16) : 0, lead ? PX(other) : PX(me));
    }
    if (spare == NCAR)
        return;
    int32_t from = apart > 0 ? apart : 0;   /* whoever leads, from me */
    bool behind = first >= n;
    if (behind) {
        if (second >= n || (apart < SEGS(18) && apart > -SEGS(18)))
            return;
        from = apart > 0 ? 0 : apart;
    }
    car_new(spare);
    if (behind && apart < SEGS(FAR_AHEAD) && apart > -SEGS(FAR_AHEAD)) /* between the two there's only a little that neither sees */
        cars.ahead[spare] = SEGS(15) | (cars.ahead[spare] & 0xFFFF);
    cars.ahead[spare] += from;
}

/* ---- the states, for one player ---- */

static void start_line(void)
{
    memset(&me, 0, sizeof(me));
    who = 0;
    chain = chain_t = 0;
    for (uint8_t i = 0; i < NCAR; i++) {
        car_new(i);
        cars.ahead[i] = (int32_t)(6 + i * 2) << 16 | (cars.ahead[i] & 0xFFFF); /* spread out, 2 apart */
    }
    traffic_level();
}

enum { MENU_ONE, MENU_COMPUTER, MENU_TWO, MENU_QUIT, MENUS };
static uint8_t menu, title_page;
static uint8_t menus; /* QUIT is there only if a launcher started us: without one, exit() stops a MiSTer, a Pocket, RetroArch or a web page for good */
uint8_t hard;

static void title_text(void)
{
    static const char *const names[MENUS] = {"1 PLAYER", "VS COMPUTER", "2 PLAYERS", "QUIT"};
    static const uint8_t cols[MENUS] = {4, 15, 29, 34}; /* the last on the next row */
    text_panel(9, 6, 1, 38);
    for (uint8_t i = 0; i < menus; i++) {
        uint8_t col = cols[i], row = i == MENU_QUIT ? 10 : 9;
        text_put(row, col, names[i], menu == i ? C_YELLOW : C_GREY);
        if (menu == i)
            text_char(row, col - 2, '>', C_RED);
    }
    const char *level = hard ? "HARD" : "NORMAL";
    if (menu == MENU_ONE) {
        text_put(10, 4, "^ ~", C_CYAN);
        text_put(10, 8, level, C_WHITE);
    }
    if (title_page & 1) {
        for (uint8_t i = 0; i < SCORES; i++) {
            uint8_t row = 12 + (i > 2 ? i - 3 : i), col = i > 2 ? 21 : 6;
            text_char(row, col, (char)('1' + i), C_CYAN);
            text_put(row, col + 2, saved[hard].name[i], C_WHITE);
            text_num(row, col + 6, saved[hard].score[i], 5, ' ', C_YELLOW);
            text_char(row, col + 11, '0', C_YELLOW);
        }
        if (menu != MENU_ONE)
            text_put(14, 23, level, C_GREY);
    } else {
        text_put(12, 7, "GO, GAS", C_GREY);
        text_put(12, 17, "A  OR SPACE", C_CYAN);
        text_put(13, 7, "BRAKE", C_GREY);
        text_put(13, 17, "X  OR DOWN", C_CYAN);
        text_put(14, 7, "STEER", C_GREY);
        text_put(14, 17, "STICK OR KEYS", C_CYAN);
    }
}

void title_enter(void)
{
    gfx_off();
    two = versus = false;
    stage = round_ = 0;
    score = 0;
    set_state(ST_TITLE);
    engine_stop();
    sfx_stop_pcm();
    road_scale();
    stage_load();
    start_line();
    me.autop = true;
    me.speed = 20 << 8;
    text_clear();
    title_page = 0;
    if (menu == MENU_QUIT)
        menu = MENU_ONE;
    title_text();
    gfx_logo(true);
    gfx_picture(false);
    gfx_mode();
    gfx_show();
    music_play(SONG_TITLE);
}

static void stage_enter(void)
{
    gfx_off();
    stage = debug_stage % NUM_STAGES;
    round_ = hard;
    score = 0;
    music_stop();
    stage_load();
    start_line();
    timer = info.time;
    tsub = 60;
    set_state(ST_COUNT);
    text_clear();
    gfx_logo(false);
    hud_start();
    banner(0, BANNER_STAGES + stage, 130);
    gfx_picture(false);
    gfx_mode();
    gfx_show();
    engine_start();
}

/* Back to the monitor, or a launcher */
static void quit(void)
{
    engine_stop();
    sfx_stop_pcm();
    music_stop();
    exit(0);
}

static void s_title(void)
{
    bool on = pressed(0, IN_RIGHT);
    if (menu == MENU_ONE && pressed(0, IN_UP | IN_DOWN)) {
        hard ^= 1;
        title_page = 1;         /* its scores */
        st_t = 41;              /* for a while */
        title_text();
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
    } else if (on || pressed(0, IN_LEFT)) {
        menu = (uint8_t)(menu + (on ? 1 : menus - 1)) % menus;
        title_text();
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
    } else if (pressed(0, IN_BACK) && menus > MENU_QUIT && menu != MENU_QUIT) { /* it only points there: nobody leaves by accident */
        menu = MENU_QUIT;
        title_text();
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
    }
    if (st_t > 40 && (pressed(0, IN_GO) || pressed(0, IN_START))) {
        if (menu == MENU_QUIT)
            quit();
        score = 0;
        late = 0;
        if (menu)
            wait_enter(menu == MENU_COMPUTER);
        else
            stage_enter();
        return;
    }
    if (st_t % 420 == 0) {
        title_page++;
        title_text();
    }
    drive();
    traffic();
}

static void s_count(void)
{
    if (st_t == 182) {
        banner(1, BANNER_GO, 40);
        sfx_play(SFX_GO, SFX_PRI_TOP);
        music_play(info.song);
        set_state(ST_RACE);
    } else if (st_t < 182 && st_t % 60 == 2) {
        banner(1, BANNER_3 + st_t / 60, 34);
        sfx_play(SFX_BEEP, SFX_PRI_EVENT);
    }
}

static void s_race(void)
{
    drive();
    traffic();
    if (tsub -= 2)
        return;                 /* (the gate's in load_step) */
    tsub = 60;
    if (--timer == 0) {
        banner(1, BANNER_UP, 200);
        music_play_once(SONG_OVER);
        engine_stop();
        set_state(ST_OVER);
    } else if (timer < 11) {
        sfx_play(SFX_BEEP, SFX_PRI_EVENT);
    }
}

/* ---- three letters for a high score ---- */

static uint8_t place, letter, letter_t;
static char initials[4];

static void entry_text(void)
{
    char s[4] = "___";
    memcpy(s, initials, letter + 1);
    text_put(10, 26, s, C_YELLOW);
    text_char(10, 26 + letter, s[letter], st_t & 16 ? C_CYAN : C_YELLOW);
}

static void s_over(void)
{
    drive();
    traffic();
    if (st_t < 256)
        return;
    for (place = 0; place < SCORES && score < saved[hard].score[place]; place++) {}
    if (place == SCORES || !score) {
        title_enter();
        return;
    }
    memcpy(initials, "AAA", 4);
    letter = letter_t = 0;
    set_state(ST_ENTRY);
    banner(0, BANNER_HIGH, BANNER_STAY);
    text_panel(10, 3, 7, 26);
    text_mid(12, "LEFT, RIGHT, THEN A", C_GREY);
    text_put(10, 10, "YOUR INITIALS", C_WHITE);
    music_play(SONG_TITLE);
}

static void s_entry(void)
{
    drive();
    traffic();
    /* held to a side, the letters go by */
    int8_t way = 0;
    if (held(0, IN_RIGHT) || held(0, IN_UP))
        way = 1;
    if (held(0, IN_LEFT) || held(0, IN_DOWN))
        way = -1;
    if (!way) {
        letter_t = 0;
    } else if (letter_t) {
        letter_t--;
    } else {
        letter_t = 5;
        char c = initials[letter] + way;
        initials[letter] = c > 'Z' ? 'A' : c < 'A' ? 'Z' : c;
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
    }
    if (st_t > 30 && pressed(0, IN_GO)) {
        sfx_play(SFX_OVERTAKE, SFX_PRI_HIT);
        if (++letter == 3) {
            for (uint8_t i = SCORES - 1; i > place; i--) {
                saved[hard].score[i] = saved[hard].score[i - 1];
                memcpy(saved[hard].name[i], saved[hard].name[i - 1], 4);
            }
            saved[hard].score[place] = score;
            memcpy(saved[hard].name[place], initials, 4);
            save_store();
            title_enter();
            return;
        }
        initials[letter] = initials[letter - 1];
    }
    entry_text();
}

/* ---- */

static uint8_t paused;
static bool to_title;        /* the row that's chosen in the pause */

void pause_text(uint8_t row, const char *go)
{
    text_panel(row, 1, 7, 26);
    text_put(row, 9, "A", C_GREEN);
    text_put(row, 11, go, C_WHITE);
    text_put(row, 24, "B", C_RED);
    text_put(row, 26, "TITLE", C_WHITE);
}

/* RESUME and TITLE SCREEN, as in all the games. For two they're on both halves, side by side: there's one row under the banner */
static void pause_menu(void)
{
    static const char *const names[2] = {"RESUME", "TITLE SCREEN"};
    for (uint8_t row = two ? 6 : 10; row < 16; row += 8) {
        text_panel(row, two ? 1 : 2, two ? 7 : 11, two ? 26 : 18);
        for (uint8_t i = 0; i < 2; i++) {
            uint8_t r = two ? row : row + i, col = two ? 10 + 9 * i : 15;
            text_put(r, col, names[i], to_title == i ? C_YELLOW : C_GREY);
            if (to_title == i)
                text_char(r, col - 2, '>', C_RED);
        }
        if (!two)
            break;
    }
}

static bool either(uint8_t what)
{
    return pressed(0, what) || (two && pressed(1, what));
}

static bool pausing(void)
{
    if (state == ST_PAUSE) {
        if (either(IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT)) {
            to_title = !to_title;
            pause_menu();
            sfx_play(SFX_MOVE, SFX_PRI_LOW);
        } else if (either(IN_START | IN_BACK) || (either(IN_GO) && !to_title)) {
            state = paused;
            banner_off();
            text_rows_clear(two ? 3 : 9, two ? 5 : 4);
            if (two)
                text_rows_clear(11, 5);
            engine_start();
            music_pause(false);
        } else if (either(IN_GO)) {
            music_pause(false);
            title_enter();
        }
        return true;
    }
    if ((state == ST_RACE || state == ST_DUEL) && (pressed(0, IN_START) || (two && pressed(1, IN_START)))) {
        paused = state;
        to_title = false;
        state = ST_PAUSE;
        engine_stop();
        music_pause(true);
        if (two) {
            banner(0, BANNER_PAUSED, BANNER_STAY);
            banner(1, BANNER_PAUSED, BANNER_STAY);
        } else {
            banner_off();
            banner(0, BANNER_PAUSED, BANNER_STAY);
        }
        pause_menu();
        return true;
    }
    return false;
}

void game_init(void)
{
    menus = ria_attr_get(RIA_ATTR_LAUNCHER) > 0 ? MENUS : MENU_QUIT;
    title_enter();
}

/* A bot for the tests: it steers against the bend, to a lane that's free, and lifts off for the hard ones */
void bot(void)
{
    int16_t c = t_curve[(uint8_t)(me.lastseg + 1)] >> 6, soon = t_curve[(uint8_t)(me.lastseg + 8)] >> 6;
    if (soon < 0)
        soon = -soon;
    int8_t want = 0;
    uint8_t best = 0;
    for (uint8_t l = 0; l < 3; l++) {
        uint8_t room = 40;
        for (uint8_t i = 0; i <= car_hi; i++) {
            int8_t d = cars.to[i] - lanes[l];
            int16_t a = (int16_t)(cars.ahead[i] >> 14);
            if (d > -45 && d < 45 && a > -1 && a < room)
                room = (uint8_t)a;
        }
        uint8_t far = gap(lanes[l]);
        room = room > far / 16 ? room - far / 16 : 0;
        if (room > best) {
            best = room;
            want = lanes[l];
        }
    }
    int16_t s = (want - PX(me)) + c / 2;
    me.steer = s > 64 ? 64 : s < -64 ? -64 : (int8_t)s;
    me.gas = SPEED_HI(me) < 50 - soon / 5;
    me.brake = false;
}

void game_step(void)
{
    st_t += 2;
    if (pausing())
        return;
    if (two) {
        two_step();
        return;
    }
    if (debug_bot > 2 && state == ST_RACE)
        bot_well(debug_bot - 3);
    else if (debug_bot && state == ST_RACE)
        bot();
    else
        input_drive(0);
    switch (state) {
    case ST_TITLE: s_title(); break;
    case ST_COUNT: s_count(); break;
    case ST_RACE: s_race(); break;
    case ST_OVER: s_over(); break;
    case ST_ENTRY: s_entry(); break;
    }
}
