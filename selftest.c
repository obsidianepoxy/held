/* test_core.c — the portable tests. Compiles and runs on any C compiler. */
#include "core.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int ok, const char *what) {
    if (!ok) { printf("FAIL %s\n", what); failures++; }
    else printf("ok   %s\n", what);
}

int core_selftest(void) {
    struct held_proc p[3];
    char buf[512];

    memset(p, 0, sizeof p);

    check(strcmp(held_count_text(0), "no process") == 0, "count 0");
    check(strcmp(held_count_text(1), "1 process") == 0, "count 1");
    check(strcmp(held_count_text(4), "several processes") == 0, "count 4");

    strcpy(p[0].name, "notepad.exe"); p[0].pid = 4242;
    check(held_format(p, 1, buf, sizeof buf) > 0, "format one");
    check(strcmp(buf, "notepad.exe (pid 4242)\n") == 0, "format one text");

    strcpy(p[1].name, "explorer.exe"); p[1].pid = 7;
    held_format(p, 2, buf, sizeof buf);
    check(strcmp(buf, "notepad.exe (pid 4242)\nexplorer.exe (pid 7)\n") == 0, "format two");

    p[2].name[0] = '\0'; p[2].pid = 99;
    held_format(p, 3, buf, sizeof buf);
    check(strstr(buf, "unknown (pid 99)") != NULL, "empty name becomes unknown");

    /* a buffer that cannot hold the line must not write past the end */
    char small[8];
    memset(small, 'x', sizeof small);
    check(held_format(p, 1, small, sizeof small) == 0, "short buffer returns 0");
    check(small[7] == 'x' || small[7] == '\0', "short buffer not overrun");

    check(held_format(p, 0, buf, sizeof buf) == 0 && buf[0] == '\0', "format none");

    held_summary(p, 1, buf, sizeof buf);
    check(strcmp(buf, "notepad.exe is holding it") == 0, "summary one");
    held_summary(p, 2, buf, sizeof buf);
    check(strcmp(buf, "notepad.exe and 1 more are holding it") == 0, "summary two");
    held_summary(p, 0, buf, sizeof buf);
    check(strcmp(buf, "nothing is holding it") == 0, "summary none");

    printf(failures ? "\n%d failed\n" : "\nall passed\n", failures);
    return failures;
}
