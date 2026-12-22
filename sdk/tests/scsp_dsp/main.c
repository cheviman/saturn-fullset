/**
 *    Name:         main.c
 *    Description:  The test of the SCSP's DSP stopped by scsp_init() (#973): scsp_init(), the 512 KB of sound RAM filled
 *                  with a pattern, 300 fields with nothing touching it, and the whole of it compared. It shows how many
 *                  bytes changed and the first and last address, and leaves them in VDP2 VRAM, which
 *                  sdk/tests/scsp_dsp.py reads.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The BIOS leaves its effects program running in the DSP, and its ring buffer is 64 KB of sound RAM at 0x30000: a
 *    program that isn't started through the BIOS has nothing to stop, and its run says nothing (the yellow screen).
 *
 *    The control (CMakeLists.txt, SCSP_DSP_CONTROL) does what scsp_init() did before #973, the 68000 stopped and the
 *    interrupts masked and cleared, and leaves the DSP: 0x30000 to 0x3FFFF must come out changed, and its screen red.
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "scsp_dsp_test.h"

_Static_assert(SDT_RAM_BYTES == SCSP_SOUND_MEMORY_SIZE, "scsp_dsp_test.h's sound RAM is not Janus's");

#ifndef SCSP_DSP_CONTROL
#define SCSP_DSP_CONTROL	0
#endif
#if SCSP_DSP_CONTROL
#define VERSION			"scsp_dsp 0.1.0 (#973) CONTROL"
#define START			"the DSP left running, as before #973"
#else
#define VERSION			"scsp_dsp 0.1.0 (#973)"
#define START			"scsp_init()"
#endif

// Sound RAM as the SH-2 reaches it, cache-through, in the SCSP's 16-bit words (ST-077-R2 p. 19).
#define SOUND_RAM		((volatile uint16_t *)0x25A00000UL)
#define MPRO			((volatile uint16_t *)SCSP(SDT_MPRO))
#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + SDT_RECORD_OFFSET))

// The back screen says the verdict: green when no byte changed, red when one did, yellow when the DSP had no program to
// stop, so that nothing changing proves nothing.
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define COLOR_OPEN		RGB1555(1, 16, 16, 0)
#define COLOR_RUNNING		RGB1555(1, 0, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

typedef struct {
	uint32_t changed;	// bytes that aren't the pattern's
	uint32_t in_ring;	// those in the BIOS's ring buffer
	uint32_t first;		// the first one's address, SDT_NONE with none
	uint32_t last;		// the last one's
} found_t;

static inline uint16_t
_pattern(uint32_t word)
{
	return (uint16_t)(((word * SDT_PATTERN_STEP) >> SDT_PATTERN_SHIFT) | SDT_PATTERN_ODD);
}

// The DSP's steps that hold something: 100 in what the BIOS 1.00a (U) leaves (scsp_dsp.c).
//? The manual gives MPRO as read and written (ST-077-R2 p. 107); no console has read it here yet.
static uint32_t
_steps_count(void)
{
	uint32_t steps = 0;

	for (uint32_t step = 0; step < SDT_MPRO_STEPS; step++) {
		uint16_t any = 0;

		for (uint32_t i = 0; i < SDT_MPRO_STEP_WORDS; i++) {
			any |= MPRO[step * SDT_MPRO_STEP_WORDS + i];
		}
		steps += (any != 0) ? 1 : 0;
	}

	return steps;
}

static void
_start(void)
{
#if SCSP_DSP_CONTROL
	// scsp_init() 0.1.0, line for line.
	smpc_smc_sndoff_call();
	scsp_scieb_set(0);
	scsp_mcieb_set(0);
	scsp_scire_set(SCSP_INT_ALL);
	scsp_mcire_set(SCSP_INT_ALL);
#else
	scsp_init();
#endif
}

static void
_byte_changed(found_t *found, uint32_t address)
{
	if (found->changed == 0) {
		found->first = address;
	}
	found->last = address;
	found->changed++;
	if (address >= SDT_RING_FIRST && address < SDT_RING_END) {
		found->in_ring++;
	}
}

// Each word is read once: with the DSP running, a second read could give another value.
static found_t
_compare(void)
{
	found_t found = { .changed = 0, .in_ring = 0, .first = SDT_NONE, .last = SDT_NONE };

	for (uint32_t w = 0; w < SDT_RAM_WORDS; w++) {
		const uint16_t wrong = SOUND_RAM[w] ^ _pattern(w);

		if ((wrong & 0xFF00) != 0) {
			_byte_changed(&found, 2 * w);
		}
		if ((wrong & 0x00FF) != 0) {
			_byte_changed(&found, 2 * w + 1);
		}
	}

	return found;
}

static void
_page(uint32_t steps_before, uint32_t steps_after, const found_t *found)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\n");
	dbgio_printf(START "\n");
	dbgio_printf("sound RAM filled, %d fields, compared\n\n", SDT_FIELDS);
	dbgio_printf("DSP steps %lu before, %lu after\n", (unsigned long)steps_before, (unsigned long)steps_after);
	dbgio_printf("changed %lu of %lu bytes\n", (unsigned long)found->changed, (unsigned long)SDT_RAM_BYTES);
	if (found->changed != 0) {
		dbgio_printf("first %05lX, last %05lX\n", (unsigned long)found->first, (unsigned long)found->last);
		dbgio_printf("%lu of them in %05lX-%05lX\n", (unsigned long)found->in_ring, (unsigned long)SDT_RING_FIRST,
		    (unsigned long)(SDT_RING_END - 1));
	}
	if (found->changed != 0) {
		dbgio_printf("\nFAIL\n");
	} else if (steps_before == 0) {
		dbgio_printf("\nOPEN: the DSP had no program to stop\n");
	} else {
		dbgio_printf("\nPASS\n");
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	RECORD[SDT_W_DONE] = 0;

	const uint32_t steps_before = _steps_count();

	_start();

	const uint32_t steps_after = _steps_count();

	// MEM4MB is 1 before anything goes into sound memory (ST-077-R2 p. 5). MVOL 0: there is nothing to hear.
	scsp_mvol_set(scsp_mvol_pack(true, false, 0));

	for (uint32_t w = 0; w < SDT_RAM_WORDS; w++) {
		SOUND_RAM[w] = _pattern(w);
	}

	vdp2_tvmd_vblank_in_next_wait(SDT_FIELDS);

	const found_t found = _compare();

	RECORD[SDT_W_STEPS_BEFORE] = steps_before;
	RECORD[SDT_W_STEPS_AFTER] = steps_after;
	RECORD[SDT_W_CHANGED] = found.changed;
	RECORD[SDT_W_IN_RING] = found.in_ring;
	RECORD[SDT_W_FIRST] = found.first;
	RECORD[SDT_W_LAST] = found.last;
	RECORD[SDT_W_DONE] = SDT_DONE;

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (found.changed != 0) ? COLOR_FAIL :
	    ((steps_before == 0) ? COLOR_OPEN : COLOR_PASS));

	// The screen comes after the measure and the record, for a console, where no dump is read.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_page(steps_before, steps_after, &found);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
