/**
 *    Name:         symbol.c
 *    Description:  An asset's symbol, checked for every format: a C identifier, and not a name of the C library.
 *                  floor.png gave a picture named floor (#856): GCC warns of it against its own floor(), <math.h> makes
 *                  it an error, and in a program that includes neither the link gives the picture to every caller of
 *                  floor().
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */
#include "symbol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The Saturn toolchain's C library, name by name, in strcmp's order (libc_names.py writes it).
static const char *const LIBC_NAMES[] = {
#include "libc_names.inc"
};

static int
is_letter(char c)
{
	return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_');
}

int
symbol_is_c_ident(const char *s)
{
	if (!s || !is_letter(*s)) {
		return 0;
	}
	for (s++; *s; s++) {
		if (!is_letter(*s) && !(*s >= '0' && *s <= '9')) {
			return 0;
		}
	}
	return 1;
}

static int
compare_name(const void *key, const void *entry)
{
	return strcmp((const char *)key, *(const char *const *)entry);
}

int
symbol_refused(const char *symbol)
{
	if (!symbol_is_c_ident(symbol)) {
		fprintf(stderr, "satasset: '%s' is not a C identifier\n", symbol);
		return 1;
	}
	if (bsearch(symbol, LIBC_NAMES, sizeof(LIBC_NAMES) / sizeof(LIBC_NAMES[0]), sizeof(LIBC_NAMES[0]), compare_name)) {
		fprintf(stderr, "satasset: '%s' is a name of the C library: give the asset another symbol "
			"(saturn_add_asset's NAME)\n", symbol);
		return 1;
	}
	return 0;
}
