#include <string.h>
#include "settings.h"
#include "ace60pro_matrix.h"

void settings_defaults(settings_t *s) {
    memset(s, 0, sizeof(*s));
    s->magic = SETTINGS_MAGIC;
    s->global = (cfg_t){ 80, 50, 50 };
    memset(s->key, 0xFF, sizeof(s->key));
}
uint32_t settings_sum(const settings_t *s) {
    const uint8_t *p = (const uint8_t *)s;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof(*s) - sizeof(s->sum); i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
int settings_valid(const settings_t *s) {
    return s->magic == SETTINGS_MAGIC && s->sw < 9 && s->sum == settings_sum(s);
}
cfg_t settings_for(const settings_t *s, int i) {
    cfg_t c = s->key[i];
    if (c.act == KEEP) c.act = s->global.act;
    if (c.rt == KEEP)  c.rt = s->global.rt;
    if (c.bdz == KEEP) c.bdz = s->global.bdz;
    return c;
}

static int key_slot(const char *w) {
    static const char *const alias[][2] = { {"space","Spc"}, {"enter","Ent"}, {"backspace","Bksp"},
        {"lshift","LSft"}, {"rshift","RSft"}, {"lctrl","LCtl"}, {"rctrl","RCtl"} };
    for (unsigned a = 0; a < sizeof(alias) / sizeof(alias[0]); a++) if (!strcmp(w, alias[a][0])) w = alias[a][1];
    for (int i = 0; i < 64; i++) {
        const char *n = KEY_AT_SLOT[i], *p = w;
        if (!n[0]) continue;
        while (*n && *p && (*n | 0x20) == (*p | 0x20)) n++, p++;   // names are matched ignoring case
        if (!*n && !*p) return i;
    }
    return -1;
}
static void num(void (*put)(const char *), int v) {
    char b[8]; int i = 7; b[i] = 0;
    do { b[--i] = '0' + v % 10; v /= 10; } while (v);
    put(b + i);
}
static void cfg_print(void (*put)(const char *), cfg_t c) {
    put("a="); num(put, c.act); put(" r="); num(put, c.rt); put(" b="); num(put, c.bdz); put("\r\n");
}
static void show(const settings_t *s, void (*put)(const char *)) {
    put("all keys: "); cfg_print(put, s->global);
    for (int i = 0; i < 64; i++)
        if (s->key[i].act != KEEP || s->key[i].rt != KEEP || s->key[i].bdz != KEEP) {
            put("  "); put(KEY_AT_SLOT[i]); put(": "); cfg_print(put, settings_for(s, i));
        }
    put("switch type sw="); num(put, s->sw); put("   (distances in 0.01 mm, r=0 is rapid trigger off)\r\n");
}
static const char help[] =
    "r=30          set for all keys (a= actuation 10-300, r= rapid trigger 0 or 5-200, b= bottom deadzone 0-100)\r\n"
    "z x r=15      set only for those keys\r\n"
    "z x reset     those keys follow the global values again\r\n"
    "show | read | zero | save | defaults | sw=0..8\r\n";

static int parse_num(const char *p) {
    int v = 0;
    if (!*p) return -1;
    for (; *p; p++) { if (*p < '0' || *p > '9' || v > 1000) return -1; v = v * 10 + *p - '0'; }
    return v;
}

// Machine-readable lines for the config app: #G act rt bdz sw, #K slot act rt bdz own, #E
static void dump(const settings_t *s, void (*put)(const char *)) {
    put("#G "); num(put, s->global.act); put(" "); num(put, s->global.rt); put(" ");
    num(put, s->global.bdz); put(" "); num(put, s->sw); put("\r\n");
    for (int i = 0; i < 64; i++) {
        if (!KEY_AT_SLOT[i][0]) continue;
        cfg_t c = settings_for(s, i);
        int own = s->key[i].act != KEEP || s->key[i].rt != KEEP || s->key[i].bdz != KEEP;
        put("#K "); num(put, i); put(" "); num(put, c.act); put(" "); num(put, c.rt); put(" ");
        num(put, c.bdz); put(" "); num(put, own); put("\r\n");
    }
    put("#E\r\n");
}

int console_line(settings_t *s, char *line, void (*put)(const char *)) {
    uint8_t sel[64] = {0};
    int nsel = 0, reset = 0, a = -1, r = -1, b = -1, sw = -1;
    char *w = line;
    while (*w) {
        while (*w == ' ') w++;
        if (!*w) break;
        char *e = w; while (*e && *e != ' ') e++;
        char *next = *e ? e + 1 : e; *e = 0;
        if (!strcmp(w, "help") || !strcmp(w, "?")) { put(help); return ACT_NONE; }
        if (!strcmp(w, "dump")) { dump(s, put); return ACT_NONE; }
        if (!strcmp(w, "mon")) return ACT_MON;
        if (!strcmp(w, "nomon")) return ACT_NOMON;
        if (!strcmp(w, "show")) { show(s, put); return ACT_NONE; }
        if (!strcmp(w, "read")) return ACT_READ;
        if (!strcmp(w, "zero")) return ACT_ZERO;
        if (!strcmp(w, "save")) return ACT_SAVE;
        if (!strcmp(w, "defaults")) { settings_defaults(s); show(s, put); return ACT_SAVE; }
        char *eq = strchr(w + 1, '=');
        if (eq) {
            int v = parse_num(eq + 1);
            *eq = 0;
            if (!strcmp(w, "a") && v >= 10 && v <= 300) a = v;
            else if (!strcmp(w, "r") && (v == 0 || (v >= 5 && v <= 200))) r = v;
            else if (!strcmp(w, "b") && v >= 0 && v <= 100) b = v;
            else if (!strcmp(w, "sw") && v >= 0 && v < 9) sw = v;
            else { put("not a valid setting; type help\r\n"); return ACT_NONE; }
        } else if (!strcmp(w, "reset")) reset = 1;
        else {
            int k = key_slot(w);
            if (k < 0) { put("unknown word: "); put(w); put(" (type help)\r\n"); return ACT_NONE; }
            sel[k] = 1; nsel++;
        }
        w = next;
    }
    if (a < 0 && r < 0 && b < 0 && sw < 0 && !reset) { if (nsel) put("add a=, r=, b= or reset\r\n"); return ACT_NONE; }
    if (reset && !nsel) { put("name the keys to reset, or type defaults\r\n"); return ACT_NONE; }
    if (sw >= 0) s->sw = sw;
    if (!nsel) {
        if (a >= 0) s->global.act = a;
        if (r >= 0) s->global.rt = r;
        if (b >= 0) s->global.bdz = b;
    } else for (int i = 0; i < 64; i++) if (sel[i]) {
        if (reset) s->key[i] = (cfg_t){ KEEP, KEEP, KEEP };
        if (a >= 0) s->key[i].act = a;
        if (r >= 0) s->key[i].rt = r;
        if (b >= 0) s->key[i].bdz = b;
    }
    show(s, put);
    return ACT_SAVE;
}
