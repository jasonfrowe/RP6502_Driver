#ifndef ENGINE_H
#define ENGINE_H

#include <stdbool.h>
#include <stdint.h>

/* The engines, the wind and the traffic, on the PSG's channels 0-3. The tyres are samples: sfx_loop() */
void engine_start(void);
void engine_stop(void);
void engine_update(uint8_t player, uint16_t speed, bool gas);
uint8_t engine_revs(void); /* the first player's, 0 to 5 */
void engine_traffic(void); /* for one player: who's near */

#endif
