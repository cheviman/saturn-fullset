/**
 *    Name:         alloc.h
 *    Description:  The codecs test's counted heap (#50): included before anything else in a decoder's third-party
 *                  files (the build's -include), so their malloc is counted and the test says what each one takes.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CODECS_ALLOC_H
#define CODECS_ALLOC_H

// Before the names are taken, so the C library's own declarations keep theirs.
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void *codecs_malloc(size_t size);
void *codecs_calloc(size_t count, size_t size);
void *codecs_realloc(void *p, size_t size);
void codecs_free(void *p);

// The most bytes that were allocated at once since the last clear.
size_t codecs_alloc_peak_get(void);
void codecs_alloc_peak_clear(void);

#ifdef CODECS_ALLOC_TAKE
#define malloc codecs_malloc
#define calloc codecs_calloc
#define realloc codecs_realloc
#define free codecs_free
// Tremor's scratch; not every C library here has an alloca.h.
#if defined(__GNUC__) && !defined(alloca)
#define alloca __builtin_alloca
#endif
#endif

#endif
