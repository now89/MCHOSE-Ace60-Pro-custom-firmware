// Ace 60 Pro keyboard: analog scan, rapid trigger, USB keyboard + serial console.
#include <stdint.h>
#include <string.h>
#include "tusb.h"
#include "ace60pro_matrix.h"
#include "key.h"
#include "settings.h"
#include "flash.h"

#define R32(a) (*(volatile uint32_t *)(a))
#define RCC_CTLR     R32(0x40021000)
#define RCC_CFGR0    R32(0x40021004)
#define RCC_AHBPCENR R32(0x40021014)
#define RCC_APB2PCENR R32(0x40021018)
#define RCC_CFGR2    R32(0x4002102C)
#define GPIOA 0x40010800u
#define GPIOC 0x40011000u
#define CFGLR(p) R32(p)
#define OUTDR(p) R32((p) + 0x0C)
#define ADC 0x40012400u
#define ADC_STATR  R32(ADC + 0x00)
#define ADC_CTLR1  R32(ADC + 0x04)
#define ADC_CTLR2  R32(ADC + 0x08)
#define ADC_SAMPT1 R32(ADC + 0x0C)
#define ADC_SAMPT2 R32(ADC + 0x10)
#define ADC_RSQR1  R32(ADC + 0x2C)
#define ADC_RSQR3  R32(ADC + 0x34)
#define ADC_DATA   R32(ADC + 0x4C)
#define STK_CTLR R32(0xE000F000)
#define STK_CNT  R32(0xE000F008)
#define IWDG_CTLR R32(0x40003000)

static uint32_t hz = 8000000;   // internal oscillator until the PLL is up
static void delay_us(uint32_t us) {
    uint32_t start = STK_CNT, n = us * (hz / 1000000);
    while (STK_CNT - start < n) IWDG_CTLR = 0xAAAA;
}
static int wait_set(volatile uint32_t *r, uint32_t mask, uint32_t want) {
    for (uint32_t i = 0; i < 1000000; i++) { IWDG_CTLR = 0xAAAA; if ((*r & mask) == want) return 1; }
    return 0;
}
static void clock_init(void) {
    RCC_CTLR |= 1;                              // HSI on
    wait_set(&RCC_CTLR, 1u << 1, 1u << 1);
    RCC_CFGR0 &= ~3u;                           // run from HSI while reconfiguring
    wait_set(&RCC_CFGR0, 3u << 2, 0);
    RCC_CTLR &= ~(1u << 24);                    // PLL off
    wait_set(&RCC_CTLR, 1u << 25, 0);
    RCC_CTLR |= 1u << 16;                       // 8 MHz crystal on
    if (!wait_set(&RCC_CTLR, 1u << 17, 1u << 17)) return;
    RCC_CFGR2 &= ~((0xFu) | (1u << 16));        // PLL input = crystal / 1
    uint32_t c = RCC_CFGR0;
    c &= ~((0xFu << 4) | (7u << 8) | (7u << 11) | (3u << 14) | (1u << 16) | (1u << 17) | (0xFu << 18));
    c |= (4u << 8) | (3u << 14) | (1u << 16) | (10u << 18);   // APB1 /2, ADC /8, x12 = 96 MHz
    RCC_CFGR0 = c;
    RCC_CTLR |= 1u << 24;
    if (!wait_set(&RCC_CTLR, 1u << 25, 1u << 25)) return;
    RCC_CFGR0 |= 2u;                            // switch to PLL
    if (wait_set(&RCC_CFGR0, 3u << 2, 2u << 2)) hz = 96000000;
}
static void usb_clock_init(void) {
    // Same settings MCHOSE uses: crystal / 2 = 4 MHz reference, 48 MHz from the PHY.
    uint32_t c = RCC_CFGR2 & ~((7u << 24) | (1u << 27) | (3u << 28) | (1u << 30) | (1u << 31));
    RCC_CFGR2 = c | (1u << 24) | (1u << 28) | (1u << 30) | (1u << 31);
    RCC_AHBPCENR |= 1u << 11;                   // USBHS clock
    delay_us(200);
    R32(0x40023400) = (1u << 1) | (1u << 2);    // reset whatever the bootloader left behind
    delay_us(20);
    R32(0x40023400) = 0;
    delay_us(2000);
}
static void scan_init(void) {
    RCC_APB2PCENR |= (1u << 0) | (1u << 2) | (1u << 4) | (1u << 9);   // AFIO, GPIOA, GPIOC, ADC1
    CFGLR(GPIOA) = 0;                                   // PA0-PA7 analog
    uint32_t c = CFGLR(GPIOC);
    c &= ~(0x000F0FFFu);                                // PC0-2, PC4
    c |= 0x00000333u;                                   // PC0-2 push-pull outputs, PC4 analog
    CFGLR(GPIOC) = c;
    ADC_CTLR1 = 0;
    ADC_CTLR2 = 1;                                      // power on
    delay_us(20);
    ADC_CTLR2 |= 1u << 3; wait_set(&ADC_CTLR2, 1u << 3, 0);   // reset calibration
    ADC_CTLR2 |= 1u << 2; wait_set(&ADC_CTLR2, 1u << 2, 0);   // calibrate
    ADC_CTLR2 |= (7u << 17) | (1u << 20);               // software trigger
    ADC_SAMPT2 = 0x1B6DB6DBu;             // channels 0-9: 28.5 cycles
    ADC_SAMPT1 = 0x006DB6DBu;                           // channels 10-17: 28.5 cycles
    ADC_RSQR1 = 0;                                      // one conversion at a time
}
static uint16_t adc_read(unsigned ch) {
    ADC_RSQR3 = ch;
    ADC_CTLR2 |= 1u << 22;
    for (uint32_t i = 0; i < 10000 && !(ADC_STATR & 2u); i++) { }
    return (uint16_t)ADC_DATA;
}
static uint16_t raw[64];
static keyst_t key[64];
static uint8_t code[64], sent_code[64];
static settings_t set;
static cfg_t cfg[64];
static const uint16_t *curve;
static int full;

// MCHOSE's measured switch curves are still in the stock image we are merged into.
#define CURVES 0x00010454u
static uint16_t linear[CURVE_LEN];
static void apply(void) {
    curve = (const uint16_t *)(CURVES + set.sw * CURVE_LEN * 2);
    if (curve[0] > 16 || curve[340] < 1400 || curve[340] > 2000) {      // not the expected table
        for (int i = 0; i < CURVE_LEN; i++) linear[i] = i * 1600 / 340;
        curve = linear;
    }
    full = key_full(curve);
    for (int i = 0; i < 64; i++) cfg[i] = settings_for(&set, i);
}

static void usb_poll(void) { for (int i = 0; i < 3; i++) tud_int_handler(0); tud_task(); }

static void scan(void) {
    for (unsigned step = 0; step < MUX_STEPS; step++) {
        OUTDR(GPIOC) = (OUTDR(GPIOC) & ~MUX_PORT_MASK) | step;
        delay_us(8);
        for (unsigned rank = 0; rank < 4; rank++) {
            raw[step * 8 + rank * 2 + 0] = adc_read(ADC1_CH[rank]);
            raw[step * 8 + rank * 2 + 1] = adc_read(ADC2_CH[rank]);
        }
        usb_poll();
    }
}

// HID usage codes by key name. Modifiers are 0xE0-0xE7, Fn is 0xF0.
static uint8_t usage(const char *n) {
    static const struct { const char *n; uint8_t c; } t[] = {
        {"Ent",0x28},{"Esc",0x29},{"Bksp",0x2A},{"Tab",0x2B},{"Spc",0x2C},{"-",0x2D},{"=",0x2E},{"[",0x2F},
        {"]",0x30},{"\\",0x31},{";",0x33},{"'",0x34},{",",0x36},{".",0x37},{"/",0x38},{"Caps",0x39},
        {"Menu",0x65},{"LCtl",0xE0},{"LSft",0xE1},{"LAlt",0xE2},{"Win",0xE3},{"RCtl",0xE4},{"RSft",0xE5},
        {"RAlt",0xE6},{"Fn",0xF0}};
    if (n[0] && !n[1]) {
        if (n[0] >= 'a' && n[0] <= 'z') return 4 + n[0] - 'a';
        if (n[0] >= '1' && n[0] <= '9') return 0x1E + n[0] - '1';
        if (n[0] == '0') return 0x27;
    }
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) if (!strcmp(n, t[i].n)) return t[i].c;
    return 0;
}
// Fn layer: number row = F1-F12, Esc = grave, IJKL = arrows, Bksp = Delete.
static uint8_t fn_usage(uint8_t c) {
    if (c >= 0x1E && c <= 0x27) return 0x3A + (c - 0x1E);
    if (c == 0x2D) return 0x44;
    if (c == 0x2E) return 0x45;
    if (c == 0x29) return 0x35;
    if (c == 0x2A) return 0x4C;
    if (c == 0x0C) return 0x52;                 // i = up
    if (c == 0x0D) return 0x50;                 // j = left
    if (c == 0x0E) return 0x51;                 // k = down
    if (c == 0x0F) return 0x4F;                 // l = right
    return c;
}

static uint8_t report[8], last_report[8];
static void build_report(void) {
    int fn = 0, n = 2;
    for (int i = 0; i < 64; i++) if (code[i] == 0xF0 && key[i].down) fn = 1;
    memset(report, 0, sizeof(report));
    for (int i = 0; i < 64; i++) {
        if (!code[i] || code[i] == 0xF0) continue;
        if (!key[i].down) { sent_code[i] = 0; continue; }
        if (!sent_code[i]) sent_code[i] = fn ? fn_usage(code[i]) : code[i];   // fixed until release
        uint8_t c = sent_code[i];
        if (c >= 0xE0 && c <= 0xE7) report[0] |= 1u << (c - 0xE0);
        else if (n < 8) report[n++] = c;
    }
}

static void put(const char *s) {
    uint32_t len = strlen(s), sent = 0, start = STK_CNT;
    while (sent < len && tud_cdc_connected() && STK_CNT - start < hz / 20) {
        sent += tud_cdc_write(s + sent, len - sent);
        tud_cdc_write_flush();
        usb_poll();
        IWDG_CTLR = 0xAAAA;
    }
}
static void put_num(int v) {
    char b[12]; int i = 11; unsigned u = v < 0 ? -v : v;
    b[i] = 0;
    do { b[--i] = '0' + u % 10; u /= 10; } while (u);
    if (v < 0) b[--i] = '-';
    put(b + i);
}
static void values(void) {
    int any = 0;
    for (int i = 0; i < 64; i++) {
        if (!code[i] || key[i].travel < 10) continue;
        any = 1;
        put(KEY_AT_SLOT[i]); put(" travel "); put_num(key[i].travel);
        put(" raw "); put_num(raw[i]); put(" rest "); put_num(key[i].rest);
        put(" bottom "); put_num(key[i].bottom); put("\r\n");
    }
    if (!any) put("no key was held\r\n");
}
static void zero(void) {
    uint32_t sum[64] = {0};
    for (int s = 0; s < 64; s++) { scan(); for (int i = 0; i < 64; i++) sum[i] += raw[i]; }
    for (int i = 0; i < 64; i++) key_init(&key[i], sum[i] / 64, set.span[i]);
    memset(sent_code, 0, sizeof(sent_code));
}
static void save(void) {
    for (int i = 0; i < 64; i++) {
        int span = key[i].rest - key[i].bottom;
        // keep bottoms that were really reached, not the starting guess
        if (code[i] && span != START_SPAN && span >= 500 && span <= 1800) set.span[i] = span;
    }
    set.sum = settings_sum(&set);
    put(flash_save(&set, sizeof(set)) ? "saved\r\n" : "SAVE FAILED - settings last until unplugged\r\n");
}
static void load(void) {
    memcpy(&set, flash_data(), sizeof(set));
    if (!settings_valid(&set)) settings_defaults(&set);
}
static int pending, monitoring;
// "#T slot=travel ..." 30 times a second. Skipped, never waited for, if the computer is not reading.
static void monitor(void) {
    static uint32_t last;
    static char out[640];
    if (!monitoring || STK_CNT - last < hz / 30) return;
    last = STK_CNT;
    if (!tud_cdc_connected()) { monitoring = 0; return; }
    unsigned n = 0;
    out[n++] = '#'; out[n++] = 'T';
    for (int i = 0; i < 64; i++) {
        int t = key[i].travel;
        if (!code[i] || (t < 3 && !key[i].down)) continue;
        out[n++] = ' ';
        if (i >= 10) out[n++] = '0' + i / 10;
        out[n++] = '0' + i % 10;
        out[n++] = key[i].down ? '*' : '=';
        if (t >= 100) out[n++] = '0' + t / 100 % 10;
        if (t >= 10) out[n++] = '0' + t / 10 % 10;
        out[n++] = '0' + t % 10;
    }
    out[n++] = '\r'; out[n++] = '\n';
    if (tud_cdc_write_available() < n) return;
    tud_cdc_write(out, n);
    tud_cdc_write_flush();
}
static uint32_t pending_at;
static void console(void) {
    static char line[96]; static unsigned n;
    if (pending && (int32_t)(STK_CNT - pending_at) >= 0) {
        if (pending == ACT_ZERO) { zero(); put("zeroed\r\n"); } else values();
        pending = 0;
    }
    while (tud_cdc_available()) {
        int ch = tud_cdc_read_char();
        if (ch == '\r' || ch == '\n') {
            put("\r\n");
            line[n] = 0; n = 0;
            int act = console_line(&set, line, put);
            apply();
            if (act == ACT_SAVE) save();
            if (act == ACT_MON) monitoring = 1;
            if (act == ACT_NOMON) monitoring = 0;
            if (act == ACT_READ) { put("hold a key now...\r\n"); pending = act; pending_at = STK_CNT + hz * 3; }
            if (act == ACT_ZERO) { put("hands off...\r\n"); pending = act; pending_at = STK_CNT + hz * 2; }
            put("> ");
        } else if (ch == 8 || ch == 127) {
            if (n) { n--; put("\b \b"); }
        } else if (ch >= 32 && ch < 127 && n < sizeof(line) - 1) {
            char e[2] = { (char)ch, 0 };
            line[n++] = (char)ch; put(e);
        }
    }
}

int main(void) {
    STK_CTLR = 5;
    clock_init();
    usb_clock_init();
    scan_init();
    for (int i = 0; i < 64; i++) code[i] = usage(KEY_AT_SLOT[i]);
    load();
    apply();
    delay_us(50000);                              // let the sensors settle
    tusb_rhport_init_t init = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH };
    tusb_init(0, &init);
    zero();
    for (;;) {
        IWDG_CTLR = 0xAAAA;
        scan();
        for (int i = 0; i < 64; i++) if (code[i]) key_update(&key[i], raw[i], &cfg[i], curve, full);
        build_report();
        if (memcmp(report, last_report, 8) && tud_hid_ready()) {
            if (tud_hid_keyboard_report(0, report[0], report + 2)) memcpy(last_report, report, 8);
        }
        usb_poll();
        console();
        monitor();
    }
}
uint16_t tud_hid_get_report_cb(uint8_t i, uint8_t id, hid_report_type_t t, uint8_t *b, uint16_t len) {
    (void)i; (void)id; (void)t; (void)b; (void)len; return 0;
}
void tud_hid_set_report_cb(uint8_t i, uint8_t id, hid_report_type_t t, uint8_t const *b, uint16_t len) {
    (void)i; (void)id; (void)t; (void)b; (void)len;
}
