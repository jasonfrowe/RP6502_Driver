/*
 * The game. A step is two frames: 30 a second. The rules and the numbers are the Atari 7800's (7800Driver, src/game.asm), so the
 * roads, the clock and the traffic are as they were tuned there.
 */
#include <string.h>
#include "engine.h"
#include "game.h"
#include "input.h"
#include "music.h"
#include "sfx.h"

#define GRIP 256 /* the most the tyres hold in a bend, 1/256 pixel a step */
#define KERB 96
#define WALL 165 /* the shoulder's end */

player_t me, other;
uint8_t who;
cars_t cars;
uint8_t car_lo, car_hi;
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

void swap_me(void)
{
    uint8_t *a = (uint8_t *)&me, *b = (uint8_t *)&other;
    for (uint8_t i = 0; i < sizeof(me); i++) {
        uint8_t t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
    who ^= 1;
    cars_mine();
}

/* One player has six cars to pass at first, and nine in the second round. For two it's the same, each, and the other player's is one more */
void cars_mine(void)
{
    uint8_t n = round_ ? 8 : 5 + stage / 2;
    car_lo = who && two ? SET : 0;
    car_hi = two ? car_lo + n + 1 : n;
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
    if (me.autop)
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
static void bend(void)
{
    uint8_t v = SPEED_HI(me);
    uint8_t t = (uint8_t)((uint16_t)(mulu(v, (uint16_t)v * 8)) >> 8) >> 2;
    t += t >> 1;
    int32_t f = mul(t_curve[(uint8_t)(me.lastseg + 1)], t) >> 8;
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
            uint8_t v = SPEED_HI(me);
            bool over = state == ST_OVER || state == ST_ENTRY || state == ST_HOME;
            bool gas = me.gas;
            if (me.autop)
                gas = !two || v < ai_cap;
            if (!over && !me.autop && me.brake) {
                slower(2 * 170);
            } else if (!over && gas) {
                me.speed += (uint16_t)(VMAX + 10 - v) * 2;
                if (me.speed > VMAX << 8)
                    me.speed = VMAX << 8;
            } else {
                slower(2 * 88);
            }
        }
        me.offr = px_abs() >= KERB + 8;
        if (me.offr && !me.skid && SPEED_HI(me) >= 18) /* sliding, nothing slows it: it goes on into what's there */
            slower(2 * 230);
        if (!me.autop) {
            me.px += mul(me.steer, SPEED_HI(me)) >> 1;
            bend();
        } else if (state != ST_DUEL) { /* it finds the middle by itself, and shows its wheel turned. (In a race, ai() has steered) */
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
    uint8_t t = two && other.tyres > me.tyres ? other.tyres : me.tyres;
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

uint8_t gap(int8_t x)
{
    int16_t d = x - PX(me);
    if (d < 0)
        d = -d;
    return d > 255 ? 255 : (uint8_t)d;
}

/* Car i goes to the next lane, if there's room. From the middle one, it's likely to be ours */
static NOINLINE void change(uint8_t i)
{
    if (gap(cars.x[i]) < 30 && (rng_u8() & 128)) /* it's in our way: half of them get out of it */
        return;
    uint8_t to = 1;
    if (!cars.x[i]) {
        if (stage && px_abs() >= 30)
            to = me.px < 0 ? 0 : 2;
        else
            to = rng_u8() & 2;
    }
    int8_t x = lanes[to];
    if (cars.ahead[i] < (int32_t)4 << 16 && gap(x) < 50) /* near us, it doesn't come into our way: that wouldn't be fair */
        return;
    int8_t h = (int8_t)(cars.ahead[i] >> 16);
    for (uint8_t o = car_lo; o <= car_hi; o++) {
        if (o == i || cars.to[o] != x)
            continue;
        int16_t d = (int16_t)(cars.ahead[o] >> 16) - h;
        if (d >= -2 && d <= 2)
            return;             /* there's one there */
    }
    cars.to[i] = x;
    cars.speed[i] = (uint16_t)(lane_v[to] + round_ + stage) << 8 | (uint8_t)cars.speed[i];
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
    if (chain_t && !(chain_t -= 2))
        chain = 0;
    traffic_level();
    uint8_t last = two ? car_hi - 1 : car_hi; /* (for two, the last is the other player) */
    for (uint8_t i = car_lo; i <= last; i++) {
        int32_t a = cars.ahead[i] + ((int32_t)cars.speed[i] - me.speed) * 2;
        if (a >= (int32_t)24 << 16) /* it's leaving us behind: it waits, out of sight */
            a -= (int32_t)1 << 16;
        cars.ahead[i] = a;
        /* The computer eases off for a player who's behind, and would never catch these: out of sight, they slow down for it */
        if (two && me.autop && a >= (int32_t)CARSEE << 16 && SPEED_HI(me) >= 28 && cars.speed[i] + (4 << 8) > me.speed)
            cars.speed[i] = me.speed - ((uint16_t)(6 + (i & 3)) << 8);
        if (a < 0) {
            if (!cars.past[i]) {
                cars.past[i] = true;
                if (!me.autop)
                    passed(i);
            }
            if (a < -0x7000)    /* out of sight: it's somewhere ahead now */
                car_new(i);
            continue;
        }
        int8_t d = cars.to[i] - cars.x[i];
        uint8_t h = (uint8_t)(a >> 16);
        if (d) {
            int8_t c = (int8_t)cstep;
            cars.x[i] += d > c ? c : d < -c ? -c : d;
        } else if (h >= 2 && h < 14 && rng_u8() < swap) {
            change(i);
        }
        if (a < 0x5000)
            touch(i);
    }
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

enum { MENU_ONE, MENU_COMPUTER, MENU_TWO, MENUS };
static uint8_t menu, title_page;

static void title_text(void)
{
    static const char *const names[MENUS] = {"1 PLAYER", "VS COMPUTER", "2 PLAYERS"};
    static const uint8_t cols[MENUS] = {4, 15, 29};
    text_panel(10, 5, 1, 38);
    for (uint8_t i = 0; i < MENUS; i++) {
        uint8_t col = cols[i];
        text_put(10, col, names[i], menu == i ? C_YELLOW : C_GREY);
        if (menu == i)
            text_char(10, col - 2, '>', C_RED);
    }
    if (title_page & 1) {
        for (uint8_t i = 0; i < SCORES; i++) {
            uint8_t row = 12 + (i > 2 ? i - 3 : i), col = i > 2 ? 21 : 6;
            text_char(row, col, (char)('1' + i), C_CYAN);
            text_put(row, col + 2, saved.name[i], C_WHITE);
            text_num(row, col + 6, saved.score[i], 5, ' ', C_YELLOW);
            text_char(row, col + 11, '0', C_YELLOW);
        }
    } else {
        text_put(12, 7, "GO, GAS", C_GREY);
        text_put(12, 17, "A  OR SPACE", C_CYAN);
        text_put(13, 7, "BRAKE", C_GREY);
        text_put(13, 17, "B  OR DOWN", C_CYAN);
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
    round_ = 0;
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

static void s_title(void)
{
    bool on = pressed(0, IN_DOWN | IN_RIGHT);
    if (on || pressed(0, IN_UP | IN_LEFT)) {
        menu = (uint8_t)(menu + (on ? 1 : MENUS - 1)) % MENUS;
        title_text();
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
    }
    if (st_t > 40 && (pressed(0, IN_GO) || pressed(0, IN_START))) {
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
    for (place = 0; place < SCORES && score < saved.score[place]; place++) {}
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
                saved.score[i] = saved.score[i - 1];
                memcpy(saved.name[i], saved.name[i - 1], 4);
            }
            saved.score[place] = score;
            memcpy(saved.name[place], initials, 4);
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

void pause_text(uint8_t row, const char *go)
{
    text_panel(row, 1, 7, 26);
    text_put(row, 9, "A", C_GREEN);
    text_put(row, 11, go, C_WHITE);
    text_put(row, 24, "B", C_RED);
    text_put(row, 26, "TITLE", C_WHITE);
}

static bool pausing(void)
{
    if (state == ST_PAUSE) {
        if (pressed(0, IN_START) || pressed(0, IN_GO) || (two && (pressed(1, IN_START) || pressed(1, IN_GO)))) {
            state = paused;
            banner_off();
            text_rows_clear(two ? 3 : 9, two ? 5 : 4);
            if (two)
                text_rows_clear(11, 5);
            engine_start();
            music_pause(false);
        } else if (pressed(0, IN_BACK) || (two && pressed(1, IN_BACK))) {
            music_pause(false);
            title_enter();
        }
        return true;
    }
    if ((state == ST_RACE || state == ST_DUEL) && (pressed(0, IN_START) || (two && pressed(1, IN_START)))) {
        paused = state;
        state = ST_PAUSE;
        engine_stop();
        music_pause(true);
        if (two) {
            banner(0, BANNER_PAUSED, BANNER_STAY);
            banner(1, BANNER_PAUSED, BANNER_STAY);
            for (uint8_t r = 7; r < 16; r += 8)
                pause_text(r - 1, "GO ON");
        } else {
            banner_off();
            banner(0, BANNER_PAUSED, BANNER_STAY);
            pause_text(10, "GO ON");
        }
        return true;
    }
    return false;
}

void game_init(void)
{
    title_enter();
}

/* A bot for the tests: it steers against the bend, to a lane that's free, and lifts off for the hard ones */
static void bot(void)
{
    int16_t c = t_curve[(uint8_t)(me.lastseg + 1)] >> 6, soon = t_curve[(uint8_t)(me.lastseg + 8)] >> 6;
    if (soon < 0)
        soon = -soon;
    int8_t want = 0;
    uint8_t best = 0;
    for (uint8_t l = 0; l < 3; l++) {
        uint8_t room = 40;
        for (uint8_t i = car_lo; i <= car_hi; i++) {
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
    if (pressed(0, IN_QUIT) && state != ST_TITLE) {
        title_enter();
        return;
    }
    if (two) {
        two_step();
        return;
    }
    if (debug_bot && state == ST_RACE)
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
