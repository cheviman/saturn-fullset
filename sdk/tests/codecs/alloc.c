/**
 *    Name:         alloc.c
 *    Description:  The codecs test's counted heap (#50): see alloc.h. Each block keeps its size before it.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "alloc.h"

// Room for the size that keeps what follows aligned for any type.
#define HEADER_SIZE 16

static size_t _used;
static size_t _peak;

void *
codecs_malloc(size_t size)
{
	char * const block = malloc(size + HEADER_SIZE);

	if (block == NULL) {
		return NULL;
	}
	*(size_t *)(void *)block = size;
	_used += size;
	if (_used > _peak) {
		_peak = _used;
	}
	return block + HEADER_SIZE;
}

void *
codecs_calloc(size_t count, size_t size)
{
	void * const p = codecs_malloc(count * size);

	if (p != NULL) {
		memset(p, 0, count * size);
	}
	return p;
}

void *
codecs_realloc(void *p, size_t size)
{
	if (p == NULL) {
		return codecs_malloc(size);
	}

	const size_t old = *(size_t *)(void *)((char *)p - HEADER_SIZE);
	void * const grown = codecs_malloc(size);

	if (grown != NULL) {
		memcpy(grown, p, (old < size) ? old : size);
		codecs_free(p);
	}
	return grown;
}

void
codecs_free(void *p)
{
	if (p != NULL) {
		char * const block = (char *)p - HEADER_SIZE;

		_used -= *(size_t *)(void *)block;
		free(block);
	}
}

size_t
codecs_alloc_peak_get(void)
{
	return _peak;
}

void
codecs_alloc_peak_clear(void)
{
	_peak = _used;
}
