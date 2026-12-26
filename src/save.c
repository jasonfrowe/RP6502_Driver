/* The high scores, in SAVE:driver.dat. */
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "game.h"

#define MAGIC 0x4436 /* "6D" */
static const char path[] = "SAVE:driver.dat", new_path[] = "SAVE:driver.new";

save_t saved[2];

static uint8_t sum(const save_t *t)
{
    const uint8_t *p = (const uint8_t *)t;
    uint8_t s = 0x5A;
    for (uint8_t i = 0; i < offsetof(save_t, sum); i++)
        s = (uint8_t)((s << 1 | s >> 7) + p[i]);
    return s;
}

void save_load(void)
{
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        read(fd, saved, sizeof(saved)); /* 1.0's is half as long: the sum tells what's there */
        close(fd);
    }
    static const char names[SCORES][4] = {"RPM", "ACE", "ZIP", "VEE", "GAS"};
    for (save_t *t = saved; t < saved + 2; t++) {
        if (t->magic == MAGIC && t->sum == sum(t))
            continue;
        t->magic = MAGIC;
        for (uint8_t i = 0; i < SCORES; i++) {
            t->score[i] = (uint16_t)(SCORES - i) * 1000;
            memcpy(t->name[i], names[i], 4);
        }
        t->sum = sum(t);
    }
}

/* As the RP6502 docs advise: write a new file, then rename it over the old. */
void save_store(void)
{
    for (uint8_t i = 0; i < 2; i++)
        saved[i].sum = sum(&saved[i]);
    int fd = open(new_path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return;
    bool ok = write(fd, saved, sizeof(saved)) == (int)sizeof(saved) && syncfs(fd) == 0;
    if (close(fd) == 0 && ok)
        rename(new_path, path);
}
