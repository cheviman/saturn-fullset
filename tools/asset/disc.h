/**
 *    Name:         disc.h
 *    Description:  A converted asset as a file for the disc (#913): the arrays the C file would hold, one after another
 *                  in the bytes the SH-2 has them in, and in the header, in place of the arrays, where each one is
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_DISC_H
#define SATASSET_DISC_H

#include <stdint.h>
#include <stdio.h>

// 1 after "satasset --disc": the format's <output.c> is the file for the disc.
extern int disc_asked;

// Begins an array of the file, as the C file declares it: its symbol's suffix ("palette" for logo_palette, NULL for logo)
// and its elements' type; writable when the program changes it (a mesh's textures). It starts on DISC_ALIGN bytes, as
// the C file's do. The strings are kept, not copied.
void disc_array(const char *suffix, const char *ctype, int writable);

// A value of the array, bytes (1, 2 or 4) wide, high byte first, as the SH-2 reads it.
void disc_value(uint32_t value, int bytes);

// Into the header, for every array: its place and its bytes, <SYMBOL>_<SUFFIX>_OFFSET and _SIZE (DATA for the one with
// no suffix), and a function of the array's name that gives it from where the program read the file; then
// <SYMBOL>_FILE_SIZE.
void disc_declare(FILE *header, const char *symbol, const char *upper);

// The file. 0, or 1 with the reason on stderr.
int disc_write(const char *path);

#endif
