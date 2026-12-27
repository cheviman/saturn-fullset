/**
 *    Name:         disc.h
 *    Description:  A converted asset as a file for the disc (#913): the arrays the C file would hold, one after another
 *                  in the bytes the SH-2 has them in, and in the header, in place of the arrays, where each one is; and
 *                  the asset a PC sends again to a running program (#28): those same bytes, and its layout
 *    Version:      0.3.0
 *    Created:      24-12-2026
 *    Modified:     27-12-2026 (0.3.0: --reload and the layout, #28; 0.2.0: disc_size and disc_drop, #1050)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_DISC_H
#define SATASSET_DISC_H

#include <stdint.h>
#include <stdio.h>

// 1 after "satasset --disc": the format's <output.c> is the file for the disc.
extern int disc_asked;

// 1 after "satasset --reload": the C file is the program's, with arrays that can be written again, and the file for the
// disc is written beside it, <output.c> with .bin for its .c, as what janus reload sends (#28).
extern int reload_asked;

// Begins an array of the file, as the C file declares it: its symbol's suffix ("palette" for logo_palette, NULL for logo)
// and its elements' type; writable when the program changes it (a mesh's textures). It starts on DISC_ALIGN bytes, as
// the C file's do. The strings are kept, not copied.
void disc_array(const char *suffix, const char *ctype, int writable);

// A value of the array, bytes (1, 2 or 4) wide, high byte first, as the SH-2 reads it.
void disc_value(uint32_t value, int bytes);

// The file's bytes so far, and the end of a file that isn't to be written: the next array begins another.
size_t disc_size(void);
void disc_drop(void);

// Into the header, for every array: its place and its bytes, <SYMBOL>_<SUFFIX>_OFFSET and _SIZE (DATA for the one with
// no suffix), and a function of the array's name that gives it from where the program read the file; then
// <SYMBOL>_FILE_SIZE.
void disc_declare(FILE *header, const char *symbol, const char *upper);

// The file. 0, or 1 with the reason on stderr.
int disc_write(const char *path);

// After "satasset --reload": in the header, <symbol>_reload, which pc_link_assets_set() takes; in the C file, it and
// where each of its parts goes.
void reload_declare(FILE *header, const char *symbol);
void reload_define(FILE *source, const char *symbol, const char *upper);
// disc_write() to the C file's .bin. 0, or 1 with the reason on stderr.
int reload_write(const char *out_c);

// Into a finished header, before its last line: <SYMBOL>_LAYOUT, a CRC-32 of its text, which has the asset's sizes, its
// counts and where each part is. The same command gives the same one, so a program and a conversion made after it can be
// told to agree. 0, or 1 with the reason on stderr.
int layout_write(const char *header, const char *upper);

#endif
