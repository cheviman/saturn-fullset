/**
 *    Name:         main.c
 *    Description:  Whether the CD block's calls lose a flag of HIRQ that isn't theirs (#956): the times SCDQ goes up
 *                  over the same fields with nothing done, while the library clears its flags again and again, and while
 *                  they are cleared by a read and a write, as the library did it. cd_hirq.py compares them.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A write to HIRQ clears the bits written 0 and leaves those written 1. SCDQ is the flag to watch: with the drive
 *    paused it goes up by itself (once a field on the native), and nothing here clears it but the count, with one write
 *    long before the next. So a count can only be short by the flags something else cleared.
 *
 *    A command takes the CD block some 9,500 cycles, and the time between the read and the write was a few tens: a flag
 *    falls there once in some hundreds. A Play the library refuses because the block is busy has cleared PEND and CSCT
 *    before it is refused, and sends nothing, so CMOK put down by hand gives the same code thousands of times a field.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define HIRQ		(*(volatile uint16_t *)0x25890008UL)
#define HIRQ_CMOK	0x0001U
#define HIRQ_CSCT	0x0004U
#define HIRQ_PEND	0x0010U
#define HIRQ_SCDQ	0x0400U

// The drive settles from the program's load first.
#define SETTLE_FIELDS	120
#define WINDOW_FIELDS	200
// The clears between two looks at SCDQ.
#define CLEARS		32

typedef void (*work_t)(void);

static uint32_t _calls;
static uint32_t _sent;

static void
_none(void)
{
}

// The library's, by a Play it refuses.
static void
_library(void)
{
	_calls++;
	_sent += cd_block_cmd_disk_play(0, 150, 1) == 0;
}

// What the library did until #956: the flags cleared by a read and a write, and CMOK written 1 by another two.
static void
_read_and_write(void)
{
	HIRQ = HIRQ & (uint16_t)~(HIRQ_PEND | HIRQ_CSCT);
	HIRQ = HIRQ | HIRQ_CMOK;
}

// The times SCDQ was seen up in that many fields, with work called CLEARS times between one look and the next.
static uint32_t
_scdq_count(work_t work, uint32_t fields)
{
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t count = 0;
	bool blank = vdp2_tvmd_vblank_get();

	// The native raises SCDQ next to the V-blank-in, where its handler would be running and not the work.
	cpu_intc_mask_set(15);
	HIRQ = (uint16_t)~HIRQ_SCDQ;
	while (fields != 0) {
		for (uint32_t i = 0; i < CLEARS; i++) {
			work();
		}
		if ((HIRQ & HIRQ_SCDQ) != 0) {
			HIRQ = (uint16_t)~HIRQ_SCDQ;
			count++;
		}

		const bool now = vdp2_tvmd_vblank_get();

		if (now && !blank) {
			fields--;
		}
		blank = now;
	}
	cpu_intc_mask_set(mask);
	return count;
}

int
main(void)
{
	(void)_scdq_count(_none, SETTLE_FIELDS);
	// The block is idle and answers nothing more, so CMOK stays down.
	HIRQ = (uint16_t)~HIRQ_CMOK;

	const uint32_t none = _scdq_count(_none, WINDOW_FIELDS);
	const uint32_t library = _scdq_count(_library, WINDOW_FIELDS);
	const uint32_t control = _scdq_count(_read_and_write, WINDOW_FIELDS);

	printf("none %u\n", (unsigned)none);
	printf("library %u %u %u\n", (unsigned)library, (unsigned)_calls, (unsigned)_sent);
	printf("control %u\n", (unsigned)control);
	printf("cd_hirq: end\n");

	return 0;
}
