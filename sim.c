// Stands in for the keyboard when testing the config page: reads command lines, prints replies.
#include <stdio.h>
#include <string.h>
#include "settings.h"
static void put(const char *s) { fputs(s, stdout); }
int main(void) {
    settings_t s; settings_defaults(&s);
    char b[256];
    while (fgets(b, sizeof(b), stdin)) {
        b[strcspn(b, "\r\n")] = 0;
        if (strlen(b) > 95) { printf("LINE TOO LONG\n"); continue; }
        printf("%s\r\n", b);
        int a = console_line(&s, b, put);
        if (a == ACT_SAVE) put("saved\r\n");
        if (a == ACT_MON) put("#T 40*200 37=12\r\n");
        put("> "); fflush(stdout);
    }
}
