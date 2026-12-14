/**
 *    Name:         c11.c
 *    Description:  CLOCK_MONOTONIC from a strict C11 program with no _GNU_SOURCE (#565): this file is compiled with
 *                  -std=c11 -D_POSIX_C_SOURCE=200809L (CMakeLists.txt), and clocks.py compiles it also as the default
 *                  dialect asks (no -std, no feature macro), and without Janus's sys/cdefs.h as the control
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    No feature macro of its own: CLOCK_MONOTONIC is visible because Janus says it has the Monotonic Clock option
 *    (_POSIX_MONOTONIC_CLOCK, libc/libc/sys/cdefs.h), as picolibc's time.h asks. A strict -std=c11 needs
 *    _POSIX_C_SOURCE for clock_gettime itself: ISO C has no such function, and a POSIX name in a strict ISO program
 *    is asked for with that macro (POSIX.1-2017, XSH 2.2.1).
 */

#include <time.h>

int clocks_c11_monotonic(struct timespec *ts);

int
clocks_c11_monotonic(struct timespec *ts)
{
	return clock_gettime(CLOCK_MONOTONIC, ts);
}
