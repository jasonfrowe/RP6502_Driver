#ifndef MUSIC_H
#define MUSIC_H

#include <stdbool.h>
#include <stdint.h>

/* The stages' in the order of tools/gen_art.py, for stage_t's song */
enum { SONG_COAST, SONG_MESA, SONG_NIGHT, SONG_CITY, SONG_PASS, SONG_MOOR, SONG_TITLE, SONG_OVER, SONG_NONE = 255 };

void music_init(void);
void music_play(uint8_t song); /* nothing, if it's playing already */
void music_play_once(uint8_t song);
void music_stop(void);
void music_pause(bool on);
void music_update(uint8_t frames);

#endif
