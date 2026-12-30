/**
 *    Name:         named.c
 *    Description:  A program that names fopen() and never calls it (#1220): file.py reads with nm what it carries
 *                  for the files it could open. It is built, not run.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdio.h>

#include <janus.h>

// Never set: volatile, so the compiler keeps the calls it guards, as it would a path the program seldom takes.
static volatile int _asked;

void
main(void)
{
	if (_asked != 0) {
		FILE * const f = fopen("data/hello.txt", "rb");

		if (f != NULL) {
			char c;

			_asked = (int)fread(&c, 1, 1, f);
			fclose(f);
		}
	}

	while (true) {
	}
}
