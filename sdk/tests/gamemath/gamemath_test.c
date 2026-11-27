/**
 *    Name:         gamemath_test.c
 *    Description:  Host-side test for Janus's gamemath/defs.h abs macro (the !__cplusplus branch): checks that
 *                  abs returns the magnitude of its argument, catching issue #187 (libyaul's __DEFINE_ABS
 *                  returned 0 for every number that is not negative).
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>

#include <gamemath/defs.h>

static int g_checks = 0;
static int g_failures = 0;

static void check(const char *case_name, const char *what, bool passed) {
	g_checks++;
	if (passed) {
		printf("PASS %s: %s\n", case_name, what);
	} else {
		printf("FAIL %s: %s\n", case_name, what);
		g_failures++;
	}
}

int main(void) {
	// int
	check("int 5", "abs(5) == 5", abs(5) == 5);
	check("int -5", "abs(-5) == 5", abs(-5) == 5);
	check("int 0", "abs(0) == 0", abs(0) == 0);
	check("int INT_MAX", "abs(INT_MAX) == INT_MAX", abs(INT_MAX) == INT_MAX);
	check("int -INT_MAX", "abs(-INT_MAX) == INT_MAX", abs(-INT_MAX) == INT_MAX);

	// long
	check("long 70000", "abs(70000L) == 70000L", abs(70000L) == 70000L);
	check("long -70000", "abs(-70000L) == 70000L", abs(-70000L) == 70000L);

	// long long
	check("long long 5000000000", "abs(5000000000LL) == 5000000000LL", abs(5000000000LL) == 5000000000LL);
	check("long long -5000000000", "abs(-5000000000LL) == 5000000000LL", abs(-5000000000LL) == 5000000000LL);

	// short and signed char: the _Generic's controlling expression promotes them to int, so they reach
	// abs_int, as they do on the Saturn
	check("short 300", "abs((short)300) == 300", abs((short)300) == 300);
	check("short -300", "abs((short)-300) == 300", abs((short)-300) == 300);

	// signed char
	check("signed char 100", "abs((signed char)100) == 100", abs((signed char)100) == 100);
	check("signed char -100", "abs((signed char)-100) == 100", abs((signed char)-100) == 100);

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
