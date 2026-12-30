/* test_core.c — runs the shared self test on any C compiler. */
#include "core.h"

int main(void) { return core_selftest() ? 1 : 0; }
