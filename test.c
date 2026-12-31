// Host tests. usage: ./t BIN_138_1.bin
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
static uint16_t curves[9][CURVE_LEN];
static const uint16_t *cv; static int full, fail;
static keyst_t k; static cfg_t c; static int noise, presses, was, pos;
#define REST 2450
static void move(int to, int step, int hold) {      // pos = ADC counts below rest
    while (pos != to || hold-- > 0) {
        if (pos < to) pos = pos + step > to ? to : pos + step;
        else if (pos > to) pos = pos - step < to ? to : pos - step;
        int d = key_update(&k, REST - pos + (noise ? rand() % (2*noise+1) - noise : 0), &c, cv, full);
        if (d && !was) presses++;
        was = d;
    }
}
static int at(int mm100) { return cv[mm100] * 1000 / 1600; }    // counts for a distance, 1000-count span
static void expect(const char *n, int want, int down) {
    if (presses != want || was != down) { printf("FAIL %s presses %d want %d down %d act %d rt %d bdz %d\n", n, presses, want, was, c.act, c.rt, c.bdz); fail++; }
}
static char out[4096];
static void cap(const char *s) { strncat(out, s, sizeof(out) - strlen(out) - 1); }
static int run(settings_t *s, const char *cmd) { char b[96]; strcpy(b, cmd); out[0] = 0; return console_line(s, b, cap); }
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d\n", __LINE__); fail++; } } while (0)
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0xb454, SEEK_SET);
    if (!f || fread(curves, 1, sizeof(curves), f) != sizeof(curves)) return 2;
    int rts[] = {10, 30, 50, 80, 0}, steps[] = {1, 3, 20, 200}, bdzs[] = {0, 50}, acts[] = {30, 80, 200}, runs = 0;
    for (int sw = 0; sw < 9; sw += 6)
    for (int a = 0; a < 3; a++) for (int r = 0; r < 5; r++) for (int s = 0; s < 4; s++) for (int b = 0; b < 2; b++) {
        cv = curves[sw]; full = key_full(cv);
        c = (cfg_t){ acts[a], rts[r], bdzs[b] }; srand(runs++); noise = 0; presses = was = pos = 0;
        key_init(&k, REST, 1000); noise = 5;
        move(0, 1, 4000);             expect("idle", 0, 0);
        move(1000, steps[s], 3000);   expect("hold bottom", 1, 1);
        move(0, steps[s], 3000);      expect("release", 1, 0);
        for (int i = 0; i < 20; i++) { move(1000, steps[s], 20); move(0, steps[s], 20); }
        expect("20 taps", 21, 0);
        move(at(250), steps[s], 3000); expect("hold middle", 22, 1);
        move(0, steps[s], 100);        expect("lift", 22, 0);
    }
    cv = curves[0]; full = key_full(cv); c = (cfg_t){80, 10, 0}; noise = 0; presses = was = pos = 0; key_init(&k, REST, 1000); noise = 4;
    move(1000, 3, 50); for (int i = 0; i < 30; i++) { move(850, 3, 10); move(1000, 3, 10); }
    expect("small moves at bottom", 31, 1);
    printf("key logic: %d combinations, full travel %d\n", runs, full);

    settings_t s; settings_defaults(&s);
    CHECK(run(&s, "r=30") == ACT_SAVE && s.global.rt == 30);
    CHECK(run(&s, "z x space r=15 a=40") == ACT_SAVE);
    CHECK(run(&s, "show") == ACT_NONE && strstr(out, "z: a=40 r=15 b=50") && strstr(out, "Spc: a=40"));
    int set = 0; for (int i = 0; i < 64; i++) set += s.key[i].rt == 15; CHECK(set == 3);
    CHECK(run(&s, "a=100") == ACT_SAVE && s.global.act == 100);
    CHECK(run(&s, "z reset") == ACT_SAVE);
    set = 0; for (int i = 0; i < 64; i++) set += s.key[i].rt == 15; CHECK(set == 2);
    CHECK(run(&s, "- = [ ] \\ ; ' , . / b=20") == ACT_SAVE && strstr(out, "=: a=100"));
    CHECK(run(&s, "r=3") == ACT_NONE && s.global.rt == 30);
    CHECK(run(&s, "a=9999999999") == ACT_NONE && s.global.act == 100);
    CHECK(run(&s, "zz r=10") == ACT_NONE && strstr(out, "unknown"));
    CHECK(run(&s, "reset") == ACT_NONE);
    CHECK(run(&s, "read") == ACT_READ && run(&s, "zero") == ACT_ZERO && run(&s, "") == ACT_NONE);
    s.sum = settings_sum(&s); CHECK(settings_valid(&s)); s.global.act++; CHECK(!settings_valid(&s));
    memset(&s, 0xFF, sizeof(s)); CHECK(!settings_valid(&s));
    CHECK(run((settings_defaults(&s), &s), "defaults") == ACT_SAVE);
    printf("%d failures\n", fail);
    return fail != 0;
}
