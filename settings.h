#pragma once
#include <stdint.h>
#include "key.h"
#define KEEP 0xFFFF             // per-key value: use the global one
#define SETTINGS_MAGIC 0x41433632u
typedef struct {
    uint32_t magic;
    uint16_t sw, pad;
    cfg_t global, key[64];
    uint16_t span[64];
    uint32_t sum;
} settings_t;
void settings_defaults(settings_t *s);
uint32_t settings_sum(const settings_t *s);
int  settings_valid(const settings_t *s);
cfg_t settings_for(const settings_t *s, int slot);
// Runs one console line. Returns an action for the main loop.
enum { ACT_NONE, ACT_SAVE, ACT_ZERO, ACT_READ, ACT_MON, ACT_NOMON };
int console_line(settings_t *s, char *line, void (*put)(const char *));
