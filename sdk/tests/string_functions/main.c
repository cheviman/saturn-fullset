/**
 *    Name:         main.c
 *    Description:  Janus's memcpy, memmove, memcmp and memchr on the SH-2 (#926), each judged by C17's definition
 *                  (7.24.2.1, 7.24.2.2, 7.24.4.1, 7.24.5.1) worked out byte by byte here, and the same judges over
 *                  functions that must fail; string_functions.py reads the counts from --sci-out.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A judge's line is "<name> <calls> <wrong>": memcpy, memmove, memcmp and memchr with 0 wrong, and the controls,
 *    control_..., with some. The bytes around each copy are judged too, and the pointer given back.
 *
 *    "bytes <copies> <with a byte store> <odd copies> <with a byte store>" says what the user break controller saw:
 *    memcpy with both addresses and the size even stores no byte, which the VDP2's color RAM doesn't take (ST-058-R2
 *    1.2, p. 3); the odd copies are the probe's control, each one storing at least one.
 *
 *    "cost <name> <source's offset> <CKS1-0> <calls> <size>:<ticks>..." are the FRT's ticks of <calls> calls, with
 *    the loop that makes them. They are information: nothing is judged by them.
 *
 *    The judges' loops go through volatile: GCC turns a plain byte loop into a call to memcpy or memset, and the
 *    function would then judge itself.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

/* The alignments of a longword */
#define OFFSETS			4U
/* Lengths of the copies, past the longest set-up of the loops (32 bytes and their remainders, three turns) */
#define COPY_SIZES		100U
#define COMPARE_SIZES		40U
/* The bytes judged on each side of what a function writes */
#define MARGIN			8U
/* What the destination holds before a copy: no source byte is the same at the same place more than by chance */
#define FILLER			0xEEU

#define BUFFER_SIZE		256U
#define COST_SIZE_MAX		1024U
/* memmove's window: the source at MOVE_FROM plus 0 to 3, the destination MOVE_DISTANCE_MAX away at most */
#define MOVE_FROM		40U
#define MOVE_DISTANCE_MAX	33
#define MOVE_WINDOW		180U

/* The SH-2's interrupt mask that holds off every interrupt (SR's I3-I0 at 15), the user break's too (level 15) */
#define INTERRUPTS_OFF		15U

/* The SH7604's user break controller, channel B, which Janus leaves to the program (cpu/ubc.h). BBRB (6.2.3,
 * pp. 112-113): CPU cycle, data access, write, byte. BRCR (6.2.9, pp. 116-119): the SH7604 mode, channel B's flag */
#define BBR_CPU_DATA_WRITE_BYTE	0x0069U
#define BBR_OFF			0x0000U
#define BRCR_CMFCB		0x0080U

typedef void *(*copy_t)(void *, const void *, size_t);
typedef int (*compare_t)(const void *, const void *, size_t);
typedef void *(*find_t)(const void *, int, size_t);

typedef struct {
	uint32_t calls;
	uint32_t wrong;
} count_t;

/* On a multiple of its size, so that the user break controller's address mask covers it whole */
static uint8_t _to[COST_SIZE_MAX + BUFFER_SIZE] __aligned(BUFFER_SIZE);
static uint8_t _from[COST_SIZE_MAX + BUFFER_SIZE] __aligned(BUFFER_SIZE);
static uint8_t _want[BUFFER_SIZE];

/* Read through volatile at each call, so that the call is the library's function and not GCC's inline copy */
static volatile copy_t _memcpy_call = memcpy;
static volatile copy_t _memmove_call = memmove;
static volatile compare_t _memcmp_call = memcmp;
static volatile find_t _memchr_call = memchr;

static void
_fill(uint8_t *buffer, uint8_t value, uint32_t size)
{
	volatile uint8_t * const bytes = buffer;

	for (uint32_t i = 0; i < size; i++) {
		bytes[i] = value;
	}
}

static void
_copy(uint8_t *to, const uint8_t *from, uint32_t size)
{
	volatile uint8_t * const bytes = to;
	volatile const uint8_t * const source = from;

	for (uint32_t i = 0; i < size; i++) {
		bytes[i] = source[i];
	}
}

static uint32_t
_differ(const uint8_t *a, const uint8_t *b, uint32_t size)
{
	volatile const uint8_t * const x = a;
	volatile const uint8_t * const y = b;

	for (uint32_t i = 0; i < size; i++) {
		if (x[i] != y[i]) {
			return 1;
		}
	}

	return 0;
}

static count_t
_copies_judge(copy_t copy)
{
	count_t count = { 0, 0 };

	for (uint32_t to = MARGIN; to < (MARGIN + OFFSETS); to++) {
		for (uint32_t from = MARGIN; from < (MARGIN + OFFSETS); from++) {
			for (uint32_t size = 0; size < COPY_SIZES; size++) {
				const uint32_t judged = to + size + MARGIN;

				_fill(_to, FILLER, judged);
				_fill(_want, FILLER, judged);
				_copy(&_want[to], &_from[from], size);

				const bool pointer = copy(&_to[to], &_from[from], size) == &_to[to];

				count.wrong += (!pointer || (_differ(_to, _want, judged) != 0)) ? 1 : 0;
				count.calls++;
			}
		}
	}

	return count;
}

static count_t
_moves_judge(copy_t move)
{
	static const uint8_t sizes[] = { 0, 1, 2, 3, 4, 5, 7, 8, 9, 12, 15, 16, 17, 20, 24, 31, 32, 33, 40, 47, 63, 64, 65, 89 };
	count_t count = { 0, 0 };

	for (uint32_t from = MOVE_FROM; from < (MOVE_FROM + OFFSETS); from++) {
		for (int32_t distance = -MOVE_DISTANCE_MAX; distance <= MOVE_DISTANCE_MAX; distance++) {
			const uint32_t to = (uint32_t)((int32_t)from + distance);

			/* Every distance up to 9, then those around the loops' 16 and 32 bytes */
			if (((distance > 9) && (distance < 15)) || ((distance > 17) && (distance < 31)) ||
			    ((distance < -9) && (distance > -15)) || ((distance < -17) && (distance > -31))) {
				continue;
			}
			for (uint32_t i = 0; i < sizeof(sizes); i++) {
				_copy(_to, _from, MOVE_WINDOW);
				_copy(_want, _from, MOVE_WINDOW);
				_copy(&_want[to], &_from[from], sizes[i]);

				const bool pointer = move(&_to[to], &_to[from], sizes[i]) == &_to[to];

				count.wrong += (!pointer || (_differ(_to, _want, MOVE_WINDOW) != 0)) ? 1 : 0;
				count.calls++;
			}
		}
	}

	return count;
}

static count_t
_compares_judge(compare_t compare)
{
	/* What the first byte that differs is over the other's: 1, 128 (its sign bit) and 255 */
	static const uint8_t steps[] = { 0x01, 0x80, 0xFF };
	count_t count = { 0, 0 };

	for (uint32_t a = 0; a < OFFSETS; a++) {
		for (uint32_t b = 0; b < OFFSETS; b++) {
			_copy(&_to[a], &_from[b], COMPARE_SIZES + 1);
			for (uint32_t size = 0; size < COMPARE_SIZES; size++) {
				/* At size, the byte right after the end: equal */
				for (uint32_t at = 0; at <= size; at++) {
					volatile uint8_t * const byte = &_to[a + at];
					const uint8_t other = _from[b + at];

					for (uint32_t k = 0; k < sizeof(steps); k++) {
						*byte = (uint8_t)(other + steps[k]);

						const int got = compare(&_to[a], &_from[b], size);
						const int want = (at == size) ? 0 : ((*byte > other) ? 1 : -1);

						count.wrong += (((got > 0) - (got < 0)) != want) ? 1 : 0;
						count.calls++;
					}
					*byte = other;
				}
			}
		}
	}

	return count;
}

static count_t
_finds_judge(find_t find)
{
	/* The byte looked for: 0, which every longword trick is about, and one with its sign bit */
	static const uint8_t values[] = { 0x00, 0xF3 };
	/* C17 7.24.5.1: the bytes are read in order and none after the first match, so a size past the object's is
	 * right when the byte is there. The address plus the size wraps past the end of the 32 bits */
	static const size_t sizes_past[] = { SIZE_MAX, SIZE_MAX / 2, 0x10000 };
	count_t count = { 0, 0 };

	_fill(_to, 0x11, BUFFER_SIZE);
	for (uint32_t a = 0; a < OFFSETS; a++) {
		for (uint32_t at = 0; at < (COMPARE_SIZES + MARGIN); at++) {
			for (uint32_t k = 0; k < sizeof(values); k++) {
				volatile uint8_t * const byte = &_to[a + at];

				/* Another one after it: the first is the one to find */
				byte[0] = values[k];
				byte[3] = values[k];
				for (uint32_t size = 0; size < COMPARE_SIZES; size++) {
					/* Converted to unsigned char (7.24.5.1): the bits over the low 8 don't count */
					const void * const got = find(&_to[a], (int)values[k] + 0x100, size);

					count.wrong += (got != ((at < size) ? &_to[a + at] : NULL)) ? 1 : 0;
					count.calls++;
				}
				for (uint32_t i = 0; i < (sizeof(sizes_past) / sizeof(sizes_past[0])); i++) {
					count.wrong += (find(&_to[a], values[k], sizes_past[i]) != &_to[a + at]) ? 1 : 0;
					count.calls++;
				}
				byte[0] = 0x11;
				byte[3] = 0x11;
			}
		}
	}

	return count;
}

/* The controls: a copy that writes nothing, one that goes up whatever the overlap, a compare that finds everything
 * equal, and a search that finds nothing */

static void *
_copy_nothing(void *to, const void *from __unused, size_t size __unused)
{
	return to;
}

static void *
_copy_up(void *to, const void *from, size_t size)
{
	_copy(to, from, size);

	return to;
}

static int
_compare_equal(const void *a __unused, const void *b __unused, size_t size __unused)
{
	return 0;
}

static void *
_find_nothing(const void *from __unused, int value __unused, size_t size __unused)
{
	return NULL;
}

/* The copies among those of the given parity in which the user break controller saw a byte stored in _to. Interrupts
 * stay off from here on: the break asked for is never taken */
static count_t
_byte_stores_count(bool odd)
{
	count_t count = { 0, 0 };

	MEMORY_WRITE(16, CPU(BBRB), BBR_OFF);
	MEMORY_WRITE(16, CPU(BARBH), (uint32_t)_to >> 16);
	MEMORY_WRITE(16, CPU(BARBL), (uint32_t)_to & 0xFFFF);
	/* The bits at 1 are out of the compare (6.2.2, p. 111): any address in _to's first BUFFER_SIZE bytes */
	MEMORY_WRITE(16, CPU(BAMRBH), 0x0000);
	MEMORY_WRITE(16, CPU(BAMRBL), BUFFER_SIZE - 1);

	for (uint32_t to = MARGIN; to < (MARGIN + OFFSETS); to += 2) {
		for (uint32_t from = MARGIN; from < (MARGIN + OFFSETS); from += 2) {
			for (uint32_t size = odd ? 1 : 0; size < COPY_SIZES; size += 2) {
				MEMORY_WRITE(16, CPU(BRCR), MEMORY_READ(16, CPU(BRCR)) & ~BRCR_CMFCB);
				MEMORY_WRITE(16, CPU(BBRB), BBR_CPU_DATA_WRITE_BYTE);
				/* Read back, so that the write is over before the copy starts */
				(void)MEMORY_READ(16, CPU(BBRB));

				(void)_memcpy_call(&_to[to], &_from[from], size);

				MEMORY_WRITE(16, CPU(BBRB), BBR_OFF);
				count.wrong += ((MEMORY_READ(16, CPU(BRCR)) & BRCR_CMFCB) != 0) ? 1 : 0;
				count.calls++;
			}
		}
	}

	return count;
}

typedef enum {
	COST_MEMCPY,
	COST_MEMMOVE,
	COST_MEMCMP,
	COST_MEMCHR,
	COST_COUNT
} cost_t;

#define COST_CALLS		8U

static void
_cost_print(cost_t which, const char *name, uint32_t offset)
{
	static const uint16_t sizes[] = { 1, 4, 8, 16, 32, 64, 256, COST_SIZE_MAX };
	static cpu_perf_t perf;
	/* The value memchr looks for: in none of the bytes, so it reads them all */
	const int missing = 0x00;

	_fill(_to, 0x11, sizeof(_to));
	for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		/* Four bytes past the start, for memmove to go down: the source is there in the same buffer */
		uint8_t * const to = (which == COST_MEMMOVE) ? &_to[4] : _to;
		uint8_t * const from = (which == COST_MEMMOVE) ? &_to[offset] : &_from[offset];

		if (which == COST_MEMCMP) {
			_copy(to, from, sizes[i]);
		}
		cpu_perf_clear(&perf);
		/* Off for this measure alone: cpu_perf counts one FRC wrap at mask 15 and loses the ones after it
		 * (cpu/perf.h), so the wrap's interrupt has to be served between one measure and the next */
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(INTERRUPTS_OFF);
		/* The first turn, not counted, brings the code and the data into the cache */
		for (uint32_t turn = 0; turn < 2; turn++) {
			if (turn == 1) {
				cpu_perf_start(&perf);
			}
			for (uint32_t call = 0; call < COST_CALLS; call++) {
				switch (which) {
				case COST_MEMCPY:
					(void)_memcpy_call(to, from, sizes[i]);
					break;
				case COST_MEMMOVE:
					(void)_memmove_call(to, from, sizes[i]);
					break;
				case COST_MEMCMP:
					(void)_memcmp_call(to, from, sizes[i]);
					break;
				default:
					(void)_memchr_call(&_to[offset], missing, sizes[i]);
					break;
				}
			}
		}
		cpu_perf_stop(&perf);
		cpu_intc_mask_set(mask);
		if (i == 0) {
			printf("cost %s %lu %u %u", name, (unsigned long)offset, (unsigned int)perf.clock_div, COST_CALLS);
		}
		printf(" %u:%lu", sizes[i], (unsigned long)cpu_perf_ticks_get(&perf));
	}
	printf("\n");
}

static void
_print(const char *name, count_t count)
{
	printf("%s %lu %lu\n", name, (unsigned long)count.calls, (unsigned long)count.wrong);
}

int
main(void)
{
	static const char * const names[COST_COUNT] = { "memcpy", "memmove", "memcmp", "memchr" };

	cpu_perf_init();
	/* Never 0, so that memchr's cost reads to the end, and no two bytes 4 apart alike */
	for (uint32_t i = 0; i < sizeof(_from); i++) {
		_from[i] = (uint8_t)(1 + ((i * 7) % 251));
	}

	_print("memcpy", _copies_judge(_memcpy_call));
	_print("memmove_apart", _copies_judge(_memmove_call));
	_print("memmove", _moves_judge(_memmove_call));
	_print("memcmp", _compares_judge(_memcmp_call));
	_print("memchr", _finds_judge(_memchr_call));

	_print("control_memcpy", _copies_judge(_copy_nothing));
	_print("control_memmove", _moves_judge(_copy_up));
	_print("control_memcmp", _compares_judge(_compare_equal));
	_print("control_memchr", _finds_judge(_find_nothing));

	for (uint32_t which = 0; which < COST_COUNT; which++) {
		for (uint32_t offset = 0; offset < 3; offset++) {
			_cost_print((cost_t)which, names[which], offset);
		}
	}

	cpu_intc_mask_set(INTERRUPTS_OFF);

	const count_t even = _byte_stores_count(false);
	const count_t odd = _byte_stores_count(true);

	printf("bytes %lu %lu %lu %lu\n", (unsigned long)even.calls, (unsigned long)even.wrong, (unsigned long)odd.calls,
		(unsigned long)odd.wrong);

	printf("done\n");

	while (true) {
	}

	return 0;
}
