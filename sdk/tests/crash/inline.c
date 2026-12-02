/**
 *    Name:         inline.c
 *    Description:  A failure inside a static function inlined twice, in a function inlined into main (#398): the
 *                  screen must list the three, innermost first, each with its own name and line
 *    Version:      0.1.0
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    level.h says what the "frame N" marks are. Before #398 the screen showed one frame here: main, with
 *    inline_read's line.
 */

#include <stdint.h>

#include <janus.h>

#include "level.h"

// GCC inlines what it chooses to, so each level says it must be: the frames are the inlined calls' whatever the
// optimization level.
#define INLINED			__attribute__((always_inline))

static volatile uint32_t _address = MISALIGNED_ADDRESS;
static volatile uint32_t _zero;

static inline INLINED uint32_t
inline_read(volatile uint32_t *from)
{
	return (*from + _zero);						// INLINE: frame 0
}

static inline INLINED uint32_t
inline_sum(uint32_t value)
{
	// The first call reads an aligned longword, so the failure is in the second of the two inlined copies.
	value += inline_read(&_zero);
	value += inline_read((volatile uint32_t *)_address);		// INLINE: frame 1

	return value;
}

int
main(void)
{
	uint32_t value = _zero;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(RUNNING_TEXT "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	value = inline_sum(value + 5);					// INLINE: frame 2

	// Not reached: the read stops the program.
	dbgio_printf("%lu\n", (unsigned long)value);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	return 0;
}
