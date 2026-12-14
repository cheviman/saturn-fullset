/**
 *    Name:         vdp2_usage.c
 *    Description:  What is used of VDP2 VRAM and colour RAM (#388): the ranges added, dbgio's and the libraries'
 *                  colour RAM claims, counted once; see vdp2/usage.h.
 *    Version:      0.1.1
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *                  14-12-2026 (0.1.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp2/cram.h>
#include <vdp2/usage.h>
#include <vdp2/vram.h>

#include <dbgio/dbgio-internal.h>

// dbgio's, read only in a program that has it: a weak reference links none of dbgio, and is NULL without it.
extern __typeof__(__dbgio_vdp2_default_vram_get) __dbgio_vdp2_default_vram_get __weak;
extern __typeof__(__dbgio_vdp2_default_cram_get) __dbgio_vdp2_default_cram_get __weak;
extern __typeof__(__dbgio_vdp2_cram_claim_get) __dbgio_vdp2_cram_claim_get __weak;

// Each memory's largest size, for the ranges added: colour RAM's in modes 1 and 2.
static const uint32_t _MEMORY_SIZE[VDP2_USAGE_MEMORIES] = {
	[VDP2_USAGE_VRAM] = VDP2_VRAM_SIZE,
	[VDP2_USAGE_CRAM] = VDP2_CRAM_SIZE
};

typedef struct range {
	const void *owner;
	uint32_t first;
	uint32_t end;
	vdp2_usage_memory_t memory;
} range_t;

static range_t _ranges[VDP2_USAGE_RANGES];
static uint32_t _count = 0;

// The pieces vdp2_usage_get counts, [first, end), sorted by first: the ranges kept, dbgio's and the three
// libraries' claims, each one in two in colour RAM's mode 0.
#define PIECES_MAX		(2 * (VDP2_USAGE_RANGES + 1 + DBGIO_VDP2_CRAM_USERS))

typedef struct piece {
	uint32_t first;
	uint32_t end;
} piece_t;

static piece_t _pieces[PIECES_MAX];
static uint32_t _piece_count;

bool
vdp2_usage_add(const void *owner, vdp2_usage_memory_t memory, uint32_t offset, uint32_t size)
{
	assert(memory < VDP2_USAGE_MEMORIES);
	assert(((offset <= _MEMORY_SIZE[memory]) && (size <= (_MEMORY_SIZE[memory] - offset))) ||
	    !"vdp2_usage_add: the range goes past the memory's end");

	if (size == 0) {
		return true;
	}

	if (_count == VDP2_USAGE_RANGES) {
		return false;
	}

	_ranges[_count].owner = owner;
	_ranges[_count].memory = memory;
	_ranges[_count].first = offset;
	_ranges[_count].end = offset + size;
	_count++;

	return true;
}

void
vdp2_usage_clear(const void *owner)
{
	uint32_t kept = 0;

	for (uint32_t i = 0; i < _count; i++) {
		if (_ranges[i].owner != owner) {
			_ranges[kept++] = _ranges[i];
		}
	}

	_count = kept;
}

// Puts [first, end), cut at size, among the pieces, in order.
static void
_piece_add(uint32_t first, uint32_t end, uint32_t size)
{
	if (end > size) {
		end = size;
	}

	if ((first >= end) || (_piece_count == PIECES_MAX)) {
		return;
	}

	uint32_t i = _piece_count++;

	for (; (i > 0) && (_pieces[i - 1].first > first); i--) {
		_pieces[i] = _pieces[i - 1];
	}

	_pieces[i].first = first;
	_pieces[i].end = end;
}

// A range of the memory: in colour RAM's mode 0, the part in the second half is the first half's.
static void
_range_add(uint32_t first, uint32_t end, uint32_t size, bool folded)
{
	_piece_add(first, end, size);

	if (folded && (end > size)) {
		_piece_add((first > size) ? (first - size) : 0, end - size, size);
	}
}

// A range of CPU addresses in colour RAM.
static void
_cram_range_add(vdp2_cram_t first, vdp2_cram_t end, uint32_t size, bool folded)
{
	if (first < end) {
		_range_add(first - VDP2_CRAM_ADDR(0), end - VDP2_CRAM_ADDR(0), size, folded);
	}
}

void
vdp2_usage_get(vdp2_usage_memory_t memory, vdp2_usage_t *usage)
{
	assert(memory < VDP2_USAGE_MEMORIES);
	assert(usage != NULL);

	const bool cram = (memory == VDP2_USAGE_CRAM);
	// Mode 0 writes each entry in both 800H-byte halves (ST-058-R2 Figure 3.10, p. 44)
	const bool folded = cram && (vdp2_cram_mode_get() == VDP2_CRAM_MODE_0);
	const uint32_t size = folded ? VDP2_CRAM_MODE_0_SIZE : _MEMORY_SIZE[memory];

	_piece_count = 0;

	for (uint32_t i = 0; i < _count; i++) {
		if (_ranges[i].memory == memory) {
			_range_add(_ranges[i].first, _ranges[i].end, size, folded);
		}
	}

	if (!cram) {
		uintptr_t first;
		uintptr_t end;

		if ((__dbgio_vdp2_default_vram_get != NULL) && __dbgio_vdp2_default_vram_get(&first, &end)) {
			_range_add(first - VDP2_VRAM_ADDR(0, 0), end - VDP2_VRAM_ADDR(0, 0), size, false);
		}
	} else {
		vdp2_cram_t first;
		vdp2_cram_t end;

		if ((__dbgio_vdp2_default_cram_get != NULL) && __dbgio_vdp2_default_cram_get(&first, &end)) {
			_cram_range_add(first, end, size, folded);
		}

		if (__dbgio_vdp2_cram_claim_get != NULL) {
			for (uint32_t user = 0; user < DBGIO_VDP2_CRAM_USERS; user++) {
				__dbgio_vdp2_cram_claim_get((dbgio_vdp2_cram_user_t)user, &first, &end);
				_cram_range_add(first, end, size, folded);
			}
		}
	}

	// The pieces are in order of their first byte: what each one has past the furthest end so far is new.
	uint32_t used = 0;
	uint32_t reached = 0;

	for (uint32_t i = 0; i < _piece_count; i++) {
		const uint32_t first = (_pieces[i].first > reached) ? _pieces[i].first : reached;

		if (_pieces[i].end > first) {
			used += _pieces[i].end - first;
			reached = _pieces[i].end;
		}
	}

	usage->size = size;
	usage->used = used;
	usage->free = size - used;
}
