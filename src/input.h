#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>

/* What a player holds, from their gamepad or their part of the keyboard. For one player, it's all theirs */
enum { IN_UP = 1, IN_DOWN = 2, IN_LEFT = 4, IN_RIGHT = 8, IN_GO = 16, IN_BACK = 32, IN_START = 64, IN_QUIT = 128 };

void input_init(void);
void input_update(void);               /* once a step */
bool held(uint8_t player, uint8_t what);
bool pressed(uint8_t player, uint8_t what); /* down in this step and not the last */
void input_drive(uint8_t player);      /* me.steer, me.gas and me.brake */

#endif
