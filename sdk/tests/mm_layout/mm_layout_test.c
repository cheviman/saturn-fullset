/**
 *    Name:         mm_layout_test.c
 *    Description:  mm/mm_layout.h against mm on the PC (cheviman/saturn-chevoz#263): a heap made and used by tlsf.c is
 *                  walked by the header's rules alone and has to give tlsf_pool_walk's blocks; and the header's
 *                  symbols are the variables internal.c, lwram.c and dram_cart_heap.c define.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    mm_layout_test <libjanus folder> [--control walk|symbol]: the controls read the pool a word late and look for a
 *    name that isn't there, and each must fail.
 *
 *    The PC's words may be 8 bytes, so the header's formulas are applied with the PC's word and lists, and its
 *    console's constants are checked apart, by the arithmetic of tlsf.c's 32-bit build. The console's build asserts
 *    the control structure's size itself (tlsf.c).
 */

#undef NDEBUG

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tlsf.c"
#include "mm_layout.h"

#define SLOTS		64
#define STEPS		4000
#define POOL_SIZE	0x40000
#define BLOCKS		1024

typedef struct block {
	const char *address;
	size_t size;
	int used;
} block_t;

typedef struct list {
	block_t block[BLOCKS];
	size_t count;
} list_t;

static int _failed;
static uint32_t _random_state = 12345;

static uint32_t
_random(void)
{
	_random_state = _random_state * 1103515245u + 12345u;
	return _random_state >> 8;
}

static void
_fail(const char *what)
{
	printf("FAIL %s\n", what);
	_failed = 1;
}

static void
_walker(void *ptr, size_t size, int used, void *user)
{
	list_t * const list = user;

	if (list->count < BLOCKS) {
		list->block[list->count] = (block_t){ ptr, size, used != 0 };
		list->count++;
	}
}

/* The header's rules and nothing of tlsf.c's: size word, flags, payload, next. */
static void
_layout_walk(const char *control, size_t skew, list_t *list)
{
	const size_t word = sizeof(size_t);
	const char *at = control + skew +
	    MM_LAYOUT_CONTROL_SIZE(word, (size_t)FL_INDEX_COUNT, (size_t)SL_INDEX_COUNT);

	list->count = 0;
	while (list->count < BLOCKS) {
		size_t w;

		memcpy(&w, at, word);
		const size_t size = w & ~(size_t)MM_LAYOUT_BLOCK_FLAG_BITS;

		if (size == 0) {
			return;
		}
		if (size > POOL_SIZE) {
			return; /* A skewed walk reads payload: stop */
		}
		list->block[list->count] = (block_t){ at + word, size, (w & MM_LAYOUT_BLOCK_FREE_BIT) == 0 };
		list->count++;
		at += word + size;
	}
}

static void
_walks_compare(tlsf_t tlsf, size_t skew, unsigned step)
{
	static list_t mine;
	static list_t layout;

	mine.count = 0;
	tlsf_pool_walk(tlsf_pool_get(tlsf), _walker, &mine);
	_layout_walk(tlsf, skew, &layout);

	int same = (mine.count == layout.count);

	for (size_t i = 0; same && (i < mine.count); i++) {
		same = (mine.block[i].address == layout.block[i].address) && (mine.block[i].size == layout.block[i].size) &&
		    (mine.block[i].used == layout.block[i].used);
	}

	if (!same) {
		char text[96];

		(void)snprintf(text, sizeof(text), "walk at step %u: tlsf %u blocks, the layout %u", step,
		    (unsigned)mine.count, (unsigned)layout.count);
		_fail(text);
	}
}

static int
_file_has(const char *libjanus, const char *file, const char *text)
{
	char path[1024];
	static char data[0x20000];

	(void)snprintf(path, sizeof(path), "%s/kernel/mm/%s", libjanus, file);

	FILE * const f = fopen(path, "rb");

	if (f == NULL) {
		return 0;
	}

	const size_t n = fread(data, 1, sizeof(data) - 1, f);

	(void)fclose(f);
	data[n] = '\0';

	return strstr(data, text) != NULL;
}

int
main(int argc, char **argv)
{
	if (argc < 2) {
		(void)printf("mm_layout_test <libjanus folder> [--control walk|symbol]\n");
		return 2;
	}

	const char * const control = ((argc > 3) && (strcmp(argv[2], "--control") == 0)) ? argv[3] : "";
	const size_t skew = (strcmp(control, "walk") == 0) ? sizeof(size_t) : 0;

	/* The header's formula against the structure, on the PC */
	if (MM_LAYOUT_CONTROL_SIZE(sizeof(size_t), (size_t)FL_INDEX_COUNT, (size_t)SL_INDEX_COUNT) != tlsf_size()) {
		_fail("control size formula");
	}

	/* The console's constants, by tlsf.c's 32-bit build: 4-byte words and alignment, FL_INDEX_MAX 30 */
	const int fl_shift = SL_INDEX_COUNT_LOG2 + 2;

	if ((MM_LAYOUT_WORD != 4) || (MM_LAYOUT_SL_INDEX_COUNT != (1 << SL_INDEX_COUNT_LOG2)) ||
	    (MM_LAYOUT_FL_INDEX_COUNT != (30 - fl_shift + 1)) || (MM_LAYOUT_TLSF_CONTROL_SIZE != 3188)) {
		_fail("the console's constants");
	}

	if ((MM_LAYOUT_BLOCK_FREE_BIT != block_header_free_bit) ||
	    (MM_LAYOUT_BLOCK_PREV_FREE_BIT != block_header_prev_free_bit)) {
		_fail("the flag bits");
	}

	static uint64_t pool[POOL_SIZE / sizeof(uint64_t)];
	tlsf_t const tlsf = tlsf_pool_create(pool, sizeof(pool));
	void *slot[SLOTS] = { NULL };

	_walks_compare(tlsf, skew, 0);

	for (unsigned step = 1; (step <= STEPS) && !_failed; step++) {
		const unsigned i = _random() % SLOTS;

		if ((slot[i] != NULL) && ((_random() & 3) == 0)) {
			slot[i] = tlsf_realloc(tlsf, slot[i], 1 + (_random() % 3000));
		} else if (slot[i] != NULL) {
			tlsf_free(tlsf, slot[i]);
			slot[i] = NULL;
		} else if ((_random() & 7) == 0) {
			slot[i] = tlsf_memalign(tlsf, 64, 1 + (_random() % 3000));
		} else {
			slot[i] = tlsf_malloc(tlsf, 1 + (_random() % 3000));
		}

		_walks_compare(tlsf, skew, step);
	}

	static const struct {
		const char *file;
		const char *name;
	} symbols[] = {
		{ "internal.c",       MM_LAYOUT_SYMBOL_USER      },
		{ "lwram.c",          MM_LAYOUT_SYMBOL_LWRAM     },
		{ "dram_cart_heap.c", MM_LAYOUT_SYMBOL_DRAM_CART }
	};

	for (size_t i = 0; i < (sizeof(symbols) / sizeof(symbols[0])); i++) {
		char text[128];

		(void)snprintf(text, sizeof(text), "static tlsf_t %s%s", symbols[i].name,
		    (strcmp(control, "symbol") == 0) ? "_no" : "");

		if (!_file_has(argv[1], symbols[i].file, text)) {
			char what[192];

			(void)snprintf(what, sizeof(what), "%s doesn't define %s", symbols[i].file, symbols[i].name);
			_fail(what);
		}
	}

	if (!_file_has(argv[1], "internal.c", ".set ___mm_layout_version")) {
		_fail("internal.c doesn't set the version symbol");
	}

	(void)printf(_failed ? "mm_layout: failed\n" : "mm_layout: ok\n");

	return _failed;
}
