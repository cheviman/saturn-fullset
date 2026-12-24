/**
 *    Name:         sjis.h
 *    Description:  Shift-JIS text into UTF-8 (#696): the encoding of many of the Saturn era's texts and tools, for
 *                  satasset's characters files and PO files.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SJIS_H
#define SATASSET_SJIS_H

#include <stddef.h>

// 1 when the len characters at name are one of the names Shift-JIS goes by (Shift_JIS, Shift-JIS, SJIS, x-sjis, CP932,
// MS932, Windows-31J), any case; else 0.
int sjis_named(const char *name, size_t len);

// The n bytes at in, Shift-JIS as Windows code page 932 has it, as UTF-8: a new block with a NUL after it, *out_n bytes
// without the NUL. Or NULL, once it has printed "satasset: <path>:<line>:<column>: <why>" for a byte that starts no
// character of the code page (columns counted in characters, from 1).
char *sjis_to_utf8(const char *path, const char *in, size_t n, size_t *out_n);

#endif
