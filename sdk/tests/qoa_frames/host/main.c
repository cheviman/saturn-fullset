/**
 *    Name:         main.c
 *    Description:  The QOA frames test's host half (#369): walks a file as the disc does and prints the case's words.
 *                  Usage: walk <file.qoa>
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "qoa_frames_test.h"

int
main(int argc, char **argv)
{
	uint32_t words[QOAF_CASE_WORDS];
	FILE *f = (argc == 2) ? fopen(argv[1], "rb") : NULL;

	if (!f || fseek(f, 0, SEEK_END) != 0) {
		fprintf(stderr, "usage: walk <file.qoa>\n");
		return 2;
	}
	const long size = ftell(f);
	// malloc's memory is aligned for any type.
	uint8_t *file = (size > 0) ? malloc((size_t)size) : NULL;

	if (!file || fseek(f, 0, SEEK_SET) != 0 || fread(file, 1, (size_t)size, f) != (size_t)size) {
		fprintf(stderr, "walk: %s: cannot read\n", argv[1]);
		return 1;
	}
	fclose(f);
	walk(file, (uint32_t)size, words);
	free(file);
	for (uint32_t i = 0; i < QOAF_CASE_WORDS; i++) {
		printf("%lu\n", (unsigned long)words[i]);
	}
	return 0;
}
