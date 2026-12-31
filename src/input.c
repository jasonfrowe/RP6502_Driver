/*
 * The controls. The Atari's paddle put the wheel where the hand was; a stick does nearly that, but gentler near its middle, and it
 * takes a few steps from one lock to the other. A d-pad or a key turns the wheel for you, as the joystick did there.
 */
#include <rp6502.h>
#include "game.h"
#include "input.h"
#include "usb_hid_keys.h"
#include "xram.h"

static uint8_t keys[32];
static gamepad_player_t pad[2];
static uint8_t now[2], last[2];

#define ALONE (!two || versus) /* one player, who has all the keys */

#define DPAD_CONNECTED 0x80
#define BTN0_A 0x01
#define BTN0_B 0x02
#define BTN0_X 0x08
#define BTN1_L2 0x01
#define BTN1_R2 0x02
#define BTN1_START 0x08
#define DEAD 12 /* of the stick's 127 */

static bool key(uint8_t code)
{
    return KEYBOARD_PRESSED(keys, code);
}

void input_init(void)
{
    xram0_set(XRAM_KEYBOARD, 0, sizeof(keyboard_t));
    xram0_set(XRAM_GAMEPAD, 0, sizeof(gamepad_t));
    xreg_ria_keyboard(XRAM_KEYBOARD);
    xreg_ria_gamepad(XRAM_GAMEPAD);
}

/* Enter and Esc pause a race, and on a menu they choose and go back. A key is what it was when it went down: or the one that
 * pauses would, still held, be the one that goes on */
static uint8_t key_as(uint8_t code, uint8_t *as, uint8_t menu)
{
    if (!key(code))
        *as = 0;
    else if (!*as)
        *as = state == ST_RACE || state == ST_DUEL ? IN_START : menu;
    return *as;
}

/* WASD's side, and the arrows' */
static uint8_t left_keys(void)
{
    return (key(KEY_W) ? IN_UP : 0) | (key(KEY_S) ? IN_DOWN : 0) | (key(KEY_A) ? IN_LEFT : 0) | (key(KEY_D) ? IN_RIGHT : 0) | (key(KEY_SPACE) ? IN_GO : 0);
}

static uint8_t right_keys(void)
{
    return (key(KEY_UP) ? IN_UP : 0) | (key(KEY_DOWN) ? IN_DOWN : 0) | (key(KEY_LEFT) ? IN_LEFT : 0) | (key(KEY_RIGHT) ? IN_RIGHT : 0) |
           (key(KEY_ENTER) || key(KEY_RIGHTCTRL) ? IN_GO : 0);
}

static uint8_t pad_held(const gamepad_player_t *g)
{
    if (!(g->dpad & DPAD_CONNECTED))
        return 0;
    uint8_t v = g->dpad & 15;   /* up, down, left, right: as ours */
    if (g->ly < -64)
        v |= IN_UP;
    if (g->ly > 64)
        v |= IN_DOWN;
    if (g->lx < -64)
        v |= IN_LEFT;
    if (g->lx > 64)
        v |= IN_RIGHT;
    if (g->btn0 & BTN0_A)
        v |= IN_GO;
    if (g->btn0 & BTN0_B)
        v |= IN_BACK;
    if (g->btn1 & BTN1_START)
        v |= IN_START;
    return v;
}

void input_update(void)
{
    xram0_read(keys, XRAM_KEYBOARD, sizeof(keys));
    xram0_read(pad, XRAM_GAMEPAD, sizeof(pad));
    last[0] = now[0];
    last[1] = now[1];
    uint8_t l = left_keys(), r = right_keys();
    now[0] = pad_held(&pad[0]) | l;
    now[1] = pad_held(&pad[1]) | r;
    if (ALONE)
        now[0] |= r;
    if (versus)
        now[1] = 0;
    static uint8_t enter, esc;
    if (key(KEY_P))
        now[0] |= IN_START;
    if (ALONE)
        now[0] |= key_as(KEY_ENTER, &enter, IN_GO);
    if (key(KEY_BACKSPACE))
        now[0] |= IN_BACK;
    now[0] |= key_as(KEY_ESC, &esc, IN_BACK);
}

bool held(uint8_t p, uint8_t what)
{
    return now[p] & what;
}

bool pressed(uint8_t p, uint8_t what)
{
    return (now[p] & what) && !(last[p] & what);
}

void input_drive(uint8_t p)
{
    const gamepad_player_t *g = &pad[p];
    bool on = g->dpad & DPAD_CONNECTED;
    uint8_t k = p ? right_keys() : left_keys();
    if (ALONE)
        k |= right_keys();
    if (ALONE && (k & IN_GO) && !key(KEY_SPACE) && !key(KEY_RIGHTCTRL))
        k &= ~IN_GO;            /* (Enter is the pause then) */
    me.gas = k & (IN_GO | IN_UP);
    me.brake = k & IN_DOWN;
    int8_t x = 0;
    if (on) {
        me.gas |= (g->btn0 & BTN0_A) || (g->btn1 & BTN1_R2) || g->r2 > 40;
        me.brake |= (g->btn0 & (BTN0_X | BTN0_B)) || (g->btn1 & BTN1_L2) || g->l2 > 40;
        k |= g->dpad & (IN_LEFT | IN_RIGHT);
        x = g->lx;
    }
    if (k & (IN_LEFT | IN_RIGHT)) {
        int8_t to = k & IN_LEFT ? (k & IN_RIGHT ? 0 : -54) : 54;
        me.steer = ease(to, me.steer, 6);
    } else if (x > DEAD || x < -DEAD) {
        uint8_t a = (uint8_t)((x < 0 ? -(int16_t)x : x) - DEAD); /* 1 to 116; half in proportion, half by its square: 65 at 104 */
        if (a > 104)
            a = 104;
        a = (uint8_t)((uint16_t)(a + (uint8_t)((uint16_t)mulu(a, a) / 104)) * 5 / 16);
        if (a > 64)
            a = 64;
        me.steer = ease(x < 0 ? -(int8_t)a : (int8_t)a, me.steer, 24);
    } else {
        me.steer = ease(0, me.steer, 12);
    }
}
