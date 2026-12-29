/**
 *    Name:         perf_meter_dbgio.c
 *    Description:  The performance meter's text on dbgio (#29), apart so that ld takes it, and dbgio with it, only for a
 *                  program that draws with it (#1178): perf_meter_init (perf_meter.h) names __perf_meter_dbgio.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <dbgio.h>
#include <scu/dma.h>
#include <vdp.h>

#include "perf_meter.h"
#include "perf_meter_dbgio.h"

// Whether hiding the text gives the program its colours back. The control sets it to 0.
#ifndef PERF_METER_COLOURS_RESTORE
#define PERF_METER_COLOURS_RESTORE	1
#endif

// The SCU DMA level dbgio_flush copies its page with (kernel/dbgio/devices/vdp2.inc). Janus's commit of the VDP2's
// registers uses it in the same handler, before, and waits for it.
#define DBGIO_DMA_LEVEL		2

// dbgio's colours with its default parameters: DEFAULT_NBGX_PAL (kernel/dbgio/devices/vdp2.c), the font's palette.
//? dbgio has no macro for them, and colour RAM's modes 0 and 2 look for them somewhere else (#355).
#define DBGIO_CRAM		VDP2_CRAM_MODE_0_OFFSET(0, 127, 0)
#define DBGIO_COLOURS		16

static uint16_t _colours_text[DBGIO_COLOURS];
static uint16_t _colours_program[DBGIO_COLOURS];

// Starts dbgio with its text hidden, and keeps its colours aside: colour RAM stays the program's until it is shown.
static void
_init(void)
{
	volatile uint16_t * const cram = (volatile uint16_t *)DBGIO_CRAM;

	dbgio_init();
	assert((dbgio_dev_selected_get() == DBGIO_DEV_NULL) &&
	    "perf_meter: dbgio is the program's: PERF_METER_OUTPUT_PROGRAM lets it draw the text its own way");

	for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
		_colours_program[i] = cram[i];
	}

	// The meter puts the program's colours back itself, so the program's palettes may take dbgio's (#355).
	dbgio_vdp2_cram_shared_set(true);
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_display_set(false);
	dbgio_dev_font_load();

	for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
		_colours_text[i] = cram[i];
		cram[i] = _colours_program[i];
	}
}

static void
_puts(const char *text)
{
	dbgio_puts(text);
}

static void
_flush(void)
{
	dbgio_flush();
	// The copy takes the bus from the master, so it is waited for here, where it is counted.
	scu_dma_transfer_wait(DBGIO_DMA_LEVEL);
}

static void
_colours_write(bool shown)
{
	volatile uint16_t * const cram = (volatile uint16_t *)DBGIO_CRAM;

	for (uint32_t i = 0; i < DBGIO_COLOURS; i++) {
		if (shown) {
			_colours_program[i] = cram[i];
			cram[i] = _colours_text[i];
		} else if (PERF_METER_COLOURS_RESTORE && (cram[i] == _colours_text[i])) {
			cram[i] = _colours_program[i];
		}
	}
}

static void
_display_set(bool shown)
{
	dbgio_display_set(shown);
	vdp2_sync();
}

const struct perf_meter_dbgio __perf_meter_dbgio = {
	.init = _init,
	.puts = _puts,
	.flush = _flush,
	.colours_write = _colours_write,
	.display_set = _display_set
};
