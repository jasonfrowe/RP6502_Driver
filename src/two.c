/*
 * Two players, one above the other: a race to the gate, the best of three. The first through it wins, or the first to be LEAD
 * segments ahead. They share the traffic, and see each other's car. The computer drives the second, if that's what was chosen.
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

/*
 * How well the computer drives. EASY waits for the other, and keeps to its lane until it's nearly too late. The others drive their own
 * race, for a time (CLAUDE.md has them). It's the settings here that are to be tuned, against the times that people get.
 */
typedef struct
{
    uint8_t pace;       /* its speed on a straight; if it waits, when it's level with the other */
    uint8_t ease, push; /* how much slower at most, when it's ahead: by 1 for 2 segments; and faster, behind: by 1 for 4 */
    uint8_t look, more; /* steps between looks at the traffic, and up to so many more: a mask */
    uint8_t sees;       /* how far, in segments */
    uint8_t turn;       /* pixels a step it goes sideways */
    uint8_t lifts;      /* it looks for the best way, and slows down for what's so near if there's none. 0: it only gets out of the way */
    int8_t care;        /* how much slower it takes bends than the tyres hold. Under 0, they slide a little, and it steers against it */
} skill_t;
static const skill_t skills[] = {
    {41, 9, 5, 14, 15, 3, 2, 0, 0},
    {44, 0, 0, 10, 7, 4, 3, 16, 3},
    {48, 0, 0, 6, 3, 4, 5, 12, 0},
};
static const char *const levels[] = {"EASY", "NORMAL", "HARD"};
#define LEVELS (sizeof(skills) / sizeof(skills[0]))
static skill_t skill;
static uint8_t level = 1;

uint8_t ai_cap;
bool ai_waits;
uint16_t race_t;
static uint8_t won;         /* whoever's home first */
static uint16_t after;      /* steps since then, or 0 */
#define PATIENCE 900        /* so long the other has to get there too */
static uint8_t ai_lane, ai_t;
static int8_t ai_x;         /* where it's going, across the road */
static uint8_t wins[2], ready[2];
static bool beside[2];
static int8_t shove[2];

static const int8_t lanes[3] = {-62, 0, 62};

static void stars(void)
{
    bool racing = state == ST_DUEL || state == ST_HOME; /* there's the time as well */
    hud_two_start(0, racing ? "P1" : "PLAYER 1", wins[0]);
    hud_two_start(1, racing ? (versus ? "CPU" : "P2") : versus ? "COMPUTER" : "PLAYER 2", wins[1]);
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

/* ---- the computer's car: by the players' rules. It only turns the wheel and works the gas, and drive() does the rest. It slows down for bends, bumps into what it doesn't see in time, and can be shoved ---- */

static bool clear(uint8_t lane)
{
    for (uint8_t i = 0; i <= car_hi; i++) {
        if (cars.ahead[i] >= SEGS(skill.sees) || cars.ahead[i] < 0)
            continue;
        int16_t d = cars.x[i] - lanes[lane];
        if (d > -40 && d < 40)
            return false;
    }
    return true;
}

static uint8_t apart(int16_t a, int16_t b)
{
    a -= b;
    return (uint8_t)(a < 0 ? -a : a);
}

/* The line with the most room, but not for a little more of it far across the road. Three of them are the lanes', and from those between
 * there's just room past a car */
#define LINES 7
static NOINLINE void look_far(void)
{
    uint8_t room[LINES];
    memset(room, skill.sees * 8, sizeof(room));
    for (uint8_t i = 0; i <= car_hi; i++) {
        if (cars.ahead[i] >= SEGS(skill.sees) || cars.ahead[i] < 0)
            continue;
        uint8_t h = (uint8_t)(cars.ahead[i] >> 13);
        int8_t x = -63;
        for (uint8_t w = 0; w < LINES; w++, x += 21) {
            if (h < room[w] && (apart(cars.x[i], x) < 41 || apart(cars.to[i], x) < 41))
                room[w] = h;
        }
    }
    int16_t best = -1000;
    int8_t x = -63;
    for (uint8_t w = 0; w < LINES; w++, x += 21) {
        int16_t s = room[w] - apart(x, PX(me)) / 8 + (x == ai_x ? 8 : 0); /* (it doesn't change its mind for little) */
        if (s > best) {
            best = s;
            ai_x = x;
        }
    }
}

/* It slows down for whoever's right in front, the more the nearer, unless it'll be past their side by the time it gets there: the wheel takes
 * some steps to turn */
static void lift(void)
{
    uint8_t v = SPEED_HI(me);
    for (uint8_t i = 0; i < car_hi + !two; i++) {
        uint8_t g = gap(cars.x[i]);
        if (cars.ahead[i] < 0 || cars.ahead[i] >= SEGS(6) || g >= 41)
            continue;
        uint8_t d = (uint8_t)(cars.ahead[i] >> 12), its = (uint8_t)(cars.speed[i] >> 8); /* 1/16 segment */
        d = d > 8 ? d - 8 : 0;  /* half a segment short of it, it's to be no faster */
        if (v > its && apart(ai_x, cars.to[i]) >= 41 && (uint16_t)(uint8_t)(41 - g + 4 * skill.turn) * (uint8_t)(v - its) < (uint16_t)d * 8 * skill.turn)
            continue;
        uint8_t cap = its - 1 + (uint8_t)((uint16_t)d * skill.lifts >> 4);
        if (cap < ai_cap)
            ai_cap = cap;
    }
}

/* How fast the tyres hold in the bend so far ahead */
static uint8_t hold(uint8_t k)
{
    static const uint8_t most[32] = {48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 46, 44, 42, 40, 39, 38, 36, 35, 34, 33, 33, 32, 31, 30, 30, 29, 28, 28, 27, 27, 26, 26};
    int8_t c = (int8_t)(t_curve[(uint8_t)(me.lastseg + k)] >> 8);
    if (c < 0)
        c = -c;
    return most[c & 31] - (c >= 8 ? skill.care : 0);
}

static void steer_well(void)
{
    uint8_t cap = hold(2);      /* the bend it's in, and one that's coming: there's time to slow down by 2 for each segment */
    for (uint8_t k = 5; k <= 11; k += 3) {
        uint8_t v = hold(k) + 2 * (k - 2);
        if (v < cap)
            cap = v;
    }
    if (cap < ai_cap)
        ai_cap = cap;

    if (!--ai_t) {              /* something in the way? It looks now and then only */
        ai_t = skill.look + (rng_u8() & skill.more);
        if (skill.lifts) {
            look_far();
        } else if (!clear(ai_lane)) {
            uint8_t to = 1;
            if (ai_lane == 1) {
                to = rng_u8() & 2;
                if (!clear(to))
                    to ^= 2;
            }
            if (clear(to))
                ai_lane = to;
            ai_x = lanes[ai_lane];
        }
    }
    if (skill.lifts)
        lift();
    int16_t d = ai_x - PX(me); /* that way */
    int8_t most = (int8_t)skill.turn, by = d > most ? most : d < -most ? -most : (int8_t)d;
    uint8_t v = SPEED_HI(me);
    int16_t wheel = 0;          /* what moves it so far, and holds it in the bend */
    if (v >= 4)
        wheel = (int16_t)(((int32_t)by * 256 + push()) * 2 / v);
    me.steer = ease((int8_t)(wheel > 64 ? 64 : wheel < -64 ? -64 : wheel), me.steer, 24); /* no faster than a stick */
    me.gas = v < ai_cap;
    me.brake = v > ai_cap + 3;
}

static void ai(void)
{
    if (!me.autop || state != ST_DUEL)
        return;
    rival();                    /* it's still where the other sees us */
    int16_t lead = (int16_t)(SEG(me) - SEG(other));
    if (lead >= 0) {
        lead >>= 1;
        ai_cap = skill.pace - (lead > skill.ease ? skill.ease : (uint8_t)lead);
    } else {
        lead = -lead >> 2;
        ai_cap = skill.pace + (lead > skill.push ? skill.push : (uint8_t)lead);
    }
    steer_well();
}

/* For the tests: one player's car, driven as the computer's is at that level */
void bot_well(uint8_t how)
{
    skill = skills[how];
    if (stage == NUM_STAGES - 1)
        skill.care -= 3;
    ai_cap = skill.pace;
    if (!ai_t)
        ai_t = 1;
    steer_well();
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

/* Is this one through the gate? The first wins, and the other drives on for a time of their own */
static void home(void)
{
    if (state != ST_DUEL || me.time)
        return;
    bool there = SEG(me) >= gate_at;
    if (!there && ((int16_t)(SEG(me) - SEG(other)) < LEAD || debug_bot == 2))
        return;
    if (there)
        me.time = race_t;
    if (!after) {
        after = 1;
        won = who;
        wins[who]++;
        bool match = wins[who] == MATCH;
        stars();
        banner(who, match ? BANNER_MATCH_WON : BANNER_WIN, 220);
        banner(who ^ 1, match ? BANNER_MATCH_LOST : BANNER_LOSE, 150);
        sfx_play(SFX_GOAL, SFX_PRI_TOP);
        if (there && debug_bot != 2)
            return;
    }
    set_state(ST_HOME);
}

/* A step for each */
static void both(void)
{
    if (state != ST_READY)
        traffic_two();
    for (uint8_t i = 0; i < 2; i++) {
        if (!me.autop && debug_bot == 1 && state == ST_DUEL)
            bot();
        else if (!me.autop)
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
    race_t = after = 0;
    skill = skills[level];
    if (stage == NUM_STAGES - 1)
        skill.care -= 3;        /* people know NEON CITY's bends better than that */
    ai_waits = skill.ease;
    if (who)
        swap_me();
    stage_load();
    memset(&me, 0, sizeof(me));
    memset(&other, 0, sizeof(other));
    me.px = -((int32_t)36 << 8); /* side by side */
    other.px = (int32_t)36 << 8;
    traffic_two_start();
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
    if (p && versus) {
        text_put(row, 3, "READY!", C_GREEN);
        text_put(row, 14, "^ ~", C_CYAN);
        text_put(row, 18, "LEVEL", C_WHITE);
        text_put(row, 25, levels[level], C_YELLOW);
        return;
    }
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
    } else if (versus && pressed(0, IN_UP | IN_DOWN)) {
        level = (uint8_t)(level + (pressed(0, IN_UP) ? 1 : LEVELS - 1)) % LEVELS;
        wait_text(1);
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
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
        ai_x = lanes[2];
        ai_t = 30;
        music_play(info.song);
        sfx_play(SFX_GO, SFX_PRI_TOP);
        set_state(ST_DUEL);
        stars();
    } else if (st_t % 60 == 2) {
        banner(0, BANNER_3 + st_t / 60, 34);
        banner(1, BANNER_3 + st_t / 60, 34);
        sfx_play(SFX_BEEP, SFX_PRI_EVENT);
    }
    both();
}

/* The next road, or the title */
static void next_or_title(uint8_t from, uint8_t to)
{
    bool go = false, back = false;
    for (uint8_t p = from; p <= to; p++) {
        go |= pressed(p, IN_GO);
        back |= pressed(p, IN_BACK);
    }
    if (back) {
        title_enter();
    } else if (go) {
        if (wins[0] == MATCH || wins[1] == MATCH)
            wins[0] = wins[1] = 0;
        music_stop();
        next_road(1);
    }
}

static void s_duel(void)
{
    race_t++;
    both();
    if (state != ST_DUEL || !after)
        return;
    if (++after == 60)          /* the winner needn't wait for the other */
        pause_text(won ? 14 : 6, "NEXT ROAD");
    if (after >= PATIENCE)
        set_state(ST_HOME);
    else if (after > 80)
        next_or_title(won, won);
}

static void s_home(void)
{
    both();
    if (st_t == 120) {
        engine_stop();
        pause_text(6, "NEXT ROAD");
        pause_text(14, "NEXT ROAD");
    }
    if (st_t > 140)
        next_or_title(0, 1);
}

void two_step(void)
{
    switch (state) {
    case ST_WAIT: s_wait(); break;
    case ST_READY: s_ready(); break;
    case ST_DUEL: s_duel(); break;
    case ST_HOME: s_home(); break;
    }
}
