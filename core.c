/* core.c — pure C, no Windows headers, so the tests run anywhere. */
#include "core.h"
#include <stdio.h>
#include <string.h>

size_t held_format(const struct held_proc *procs, int n, char *out, size_t cap) {
    size_t used = 0;
    if (!out || cap == 0) return 0;
    out[0] = '\0';

    for (int i = 0; i < n; i++) {
        const char *name = procs[i].name[0] ? procs[i].name : "unknown";
        int wrote = snprintf(out + used, cap - used, "%s (pid %lu)\n", name, procs[i].pid);
        if (wrote < 0 || (size_t)wrote >= cap - used) { out[used] = '\0'; return 0; }
        used += (size_t)wrote;
    }
    return used;
}

const char *held_count_text(int n) {
    if (n <= 0) return "no process";
    if (n == 1) return "1 process";
    return "several processes";
}

size_t held_summary(const struct held_proc *procs, int n, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    if (n <= 0) { snprintf(out, cap, "nothing is holding it"); return strlen(out); }
    const char *first = procs[0].name[0] ? procs[0].name : "unknown";
    if (n == 1) snprintf(out, cap, "%s is holding it", first);
    else snprintf(out, cap, "%s and %d more are holding it", first, n - 1);
    return strlen(out);
}
