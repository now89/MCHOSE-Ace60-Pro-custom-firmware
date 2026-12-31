#include "key.h"
#define HYST 8                  // 0.08 mm margin around the actuation point

void key_init(keyst_t *k, int raw, int span) {
    if (span < 500 || span > 1800) span = START_SPAN;
    k->filt = raw * 4; k->rest = raw; k->bottom = raw - span;
    k->travel = k->ref = 0; k->down = k->engaged = 0;
}

static int lookup(const uint16_t *curve, int pos) {      // first entry that reaches pos
    int lo = 0, hi = CURVE_LEN - 1;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (curve[mid] < pos) lo = mid + 1; else hi = mid;
    }
    return lo;
}
int key_full(const uint16_t *curve) { return lookup(curve, 1600); }

int key_update(keyst_t *k, int raw, const cfg_t *c, const uint16_t *curve, int full) {
    k->filt += raw - k->filt / 4;                       // light low-pass (filt = 4 x value)
    int v = k->filt / 4;
    // Follow the real end points: a key held while plugging in corrects itself on release.
    if (v > k->rest + 8)   { k->bottom += v - 8 - k->rest; k->rest = v - 8; }
    if (v < k->bottom)     k->bottom = v;
    int span = k->rest - k->bottom;
    if (span < 300) span = 300;
    int pos = (k->rest - v) * 1600 / span;
    if (pos > 1600) pos = 1600;
    int t = pos <= (int)curve[0] ? 0 : lookup(curve, pos);
    k->travel = t;

    if (!c->rt) {
        if (!k->down && t > c->act) k->down = 1;
        else if (k->down && t < c->act - HYST) k->down = 0;
        return k->down;
    }
    int in_bottom = c->bdz > 0 && t >= full - c->bdz;
    if (k->down) {
        // Stay held until clearly above the zone, so noise at its edge cannot double-tap.
        if (c->bdz > 0 && t >= full - c->bdz - HYST) { if (t > k->ref) k->ref = t; }
        else if (t <= c->act - HYST) { k->down = 0; k->engaged = 0; k->ref = t; }
        else if (t > k->ref) k->ref = t;                // remember the deepest point
        else if (k->ref - t >= c->rt) { k->down = 0; k->ref = t; }
    } else {
        int press = 0;
        if (t <= c->act - HYST) { k->engaged = 0; k->ref = t; }
        else if (in_bottom) press = 1;
        else if (!k->engaged) press = t > c->act;
        else if (t < k->ref) k->ref = t;                // remember the highest point
        else press = t - k->ref >= c->rt && t > c->act;
        if (press) { k->down = 1; k->engaged = 1; k->ref = t; }
    }
    return k->down;
}
