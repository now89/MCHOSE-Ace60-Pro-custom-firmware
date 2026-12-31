// One 4 KB page at 0x1F000: unused in the 1.18 image, well above this firmware.
#include <string.h>
#include "flash.h"
#define R32(a) (*(volatile uint32_t *)(a))
#define KEYR  R32(0x40022004)
#define STATR R32(0x4002200C)
#define CTLR  R32(0x40022010)
#define ADDR  R32(0x40022014)
#define PAGE_READ  0x0001F000u
#define PAGE_WRITE 0x0801F000u
static int idle(void) {
    for (uint32_t i = 0; i < 4000000; i++) { R32(0x40003000) = 0xAAAA; if (!(STATR & 1)) return 1; }
    return 0;
}
const void *flash_data(void) { return (const void *)PAGE_READ; }
int flash_save(const void *data, uint32_t len) {
    const uint8_t *p = data;
    if (len > 4096 || !idle()) return 0;
    KEYR = 0x45670123; KEYR = 0xCDEF89AB;
    CTLR |= 1u << 1; ADDR = PAGE_WRITE; CTLR |= 1u << 6;       // erase the page
    int ok = idle();
    CTLR &= ~(1u << 1);
    for (uint32_t i = 0; ok && i < len; i += 2) {
        CTLR |= 1u;
        *(volatile uint16_t *)(PAGE_WRITE + i) = (uint16_t)(p[i] | (i + 1 < len ? p[i + 1] << 8 : 0));
        ok = idle();
        CTLR &= ~1u;
    }
    CTLR |= 1u << 7;                                            // lock again
    return ok && !memcmp((const void *)PAGE_READ, data, len);
}
