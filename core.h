/* held — shared between the Windows front end and the portable tests. */
#ifndef HELD_CORE_H
#define HELD_CORE_H

#include <stddef.h>

#define HELD_NAME_MAX 128
#define HELD_MAX_PROCS 64

struct held_proc {
    unsigned long pid;
    char name[HELD_NAME_MAX];
};

/* Write the process list as text, one "name (pid 1234)" per line.
   Returns the number of bytes written (0 if it did not fit). */
size_t held_format(const struct held_proc *procs, int n, char *out, size_t cap);

/* "1 process", "3 processes", "no process" */
const char *held_count_text(int n);

/* The status line for the window: "notepad.exe and 2 more are holding it". */
size_t held_summary(const struct held_proc *procs, int n, char *out, size_t cap);

int core_selftest(void);   /* returns the number of failures */

#endif
