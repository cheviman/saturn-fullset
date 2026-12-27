/**
 *    Name:         disc.c
 *    Description:  A converted asset as a file for the disc (#913): the arrays the C file would hold, one after another
 *                  in the bytes the SH-2 has them in, and in the header, in place of the arrays, where each one is
 *    Version:      0.2.1
 *    Created:      24-12-2026
 *    Modified:     27-12-2026 (0.2.1: an array's name of any length satasset takes, #1077);
 *                  27-12-2026 (0.2.0: disc_size and disc_drop, #1050); 24-12-2026 (0.1.1: room for the arrays of a mesh with groups of lamps, #1010)
 *    Author:       Sebastian Toyos
 */
#include "disc.h"

#include <stdlib.h>
#include <string.h>

// What satasset aligns each generated array to, so a long word of any of them is read whole and a DMA starts on one.
#define DISC_ALIGN 4
// More than any format writes: a textured mesh with normals has 7.
#define DISC_ARRAYS_MAX 32
#define DISC_FIRST_CAPACITY 4096
// The name in the macros of the array with no suffix.
#define DISC_MAIN_NAME "DATA"
// The most characters an array's suffix has: a map's name and "_map" (satasset.c's MAP_NAME_MAX).
#define DISC_NAME_MAX 80

typedef struct {
	const char *suffix;
	const char *ctype;
	int writable;
	size_t offset;
	size_t size;
} DiscArray;

int disc_asked = 0;

static DiscArray arrays[DISC_ARRAYS_MAX];
static int array_count;
static uint8_t *bytes;
static size_t size;
static size_t capacity;

static void
byte_put(uint8_t value)
{
	if (size == capacity) {
		capacity = capacity ? capacity * 2 : DISC_FIRST_CAPACITY;
		uint8_t *grown = (uint8_t *)realloc(bytes, capacity);
		if (!grown) {
			fprintf(stderr, "satasset: out of memory\n");
			exit(1);
		}
		bytes = grown;
	}
	bytes[size++] = value;
}

void
disc_array(const char *suffix, const char *ctype, int writable)
{
	if (array_count == DISC_ARRAYS_MAX) {
		fprintf(stderr, "satasset: more than %d arrays in a disc file\n", DISC_ARRAYS_MAX);
		exit(1);
	}
	while (size % DISC_ALIGN != 0) {
		byte_put(0);
	}
	DiscArray a = { suffix, ctype, writable, size, 0 };
	arrays[array_count++] = a;
}

void
disc_value(uint32_t value, int count)
{
	for (int shift = (count - 1) * 8; shift >= 0; shift -= 8) {
		byte_put((uint8_t)(value >> shift));
	}
	arrays[array_count - 1].size = size - arrays[array_count - 1].offset;
}

size_t
disc_size(void)
{
	return size;
}

void
disc_drop(void)
{
	free(bytes);
	bytes = NULL;
	size = 0;
	capacity = 0;
	array_count = 0;
}

void
disc_declare(FILE *header, const char *symbol, const char *upper)
{
	fprintf(header, "/* The file for the disc: each array's place in it and its bytes, and a function that gives the array\n");
	fprintf(header, " * from where the program read the file, on %d bytes. */\n", DISC_ALIGN);
	for (int i = 0; i < array_count; i++) {
		const DiscArray *a = &arrays[i];
		char name[DISC_NAME_MAX];
		snprintf(name, sizeof(name), "%s", a->suffix ? a->suffix : DISC_MAIN_NAME);
		for (char *p = name; *p; p++) {
			if (*p >= 'a' && *p <= 'z') {
				*p = (char)(*p - 'a' + 'A');
			}
		}
		fprintf(header, "#define %s_%s_OFFSET %lu\n", upper, name, (unsigned long)a->offset);
		fprintf(header, "#define %s_%s_SIZE %lu\n", upper, name, (unsigned long)a->size);
	}
	fprintf(header, "#define %s_FILE_SIZE %lu\n", upper, (unsigned long)size);
	for (int i = 0; i < array_count; i++) {
		const DiscArray *a = &arrays[i];
		const char *constness = a->writable ? "" : "const ";
		fprintf(header, "\n");
		fprintf(header, "static inline %s%s *%s%s%s(%svoid *file) {\n", constness, a->ctype, symbol, a->suffix ? "_" : "",
			a->suffix ? a->suffix : "", constness);
		fprintf(header, "\treturn (%s%s *)((%suint8_t *)file + %lu);\n", constness, a->ctype, constness,
			(unsigned long)a->offset);
		fprintf(header, "}\n");
	}
}

int
disc_write(const char *path)
{
	FILE *f = fopen(path, "wb");
	int failed = !f || fwrite(bytes, 1, size, f) != size;
	if (f && fclose(f) != 0) {
		failed = 1;
	}
	if (failed) {
		fprintf(stderr, "satasset: cannot write %s\n", path);
	}
	return failed;
}
