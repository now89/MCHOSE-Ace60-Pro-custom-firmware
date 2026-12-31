#pragma once
#include <stdint.h>
// Distances are in 0.01 mm.
#define START_SPAN 900          // ADC counts from rest to bottom before it has been learned
#define CURVE_LEN 400
typedef struct { uint16_t act, rt, bdz; } cfg_t;                 // rt = 0 turns rapid trigger off
typedef struct { int32_t filt, rest, bottom; int travel, ref; uint8_t down, engaged; } keyst_t;
// curve[i] = sensor position (0..1600, rest..bottom) at i hundredths of a millimetre
void key_init(keyst_t *k, int raw, int span);
int  key_full(const uint16_t *curve);
int  key_update(keyst_t *k, int raw, const cfg_t *c, const uint16_t *curve, int full);
