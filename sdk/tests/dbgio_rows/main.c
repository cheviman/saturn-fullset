/**
 *    Name:         main.c
 *    Description:  dbgio's flush sends the rows that changed (#952): each VDP2 device prints, flushes and reads its
 *                  page back from VRAM. A sentinel written into a row of the page by the CPU stays while the program
 *                  doesn't write that row; with the asynchronous device, text printed between the flush and the V blank
 *                  is on screen in that V blank, above and below the rows the flush sent; a clear blanks what was
 *                  written, and a flush with nothing changed sends nothing. The last screen is for dbgio_rows.py's
 *                  frame comparison.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Lines over the master's SCI: "ok <device> <case>" or "FAIL <device> <case>", then "done". The library before #952
 *    sends the whole page at every flush: it fails the sentinel cases and passes the others.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* The default parameters' page: VRAM-B1 + 1E000H, 64 pattern names a row (dbgio.h) */
#define PAGE_ADDRESS		VDP2_VRAM_ADDR(3, 0x01E000)
#define PAGE_COLUMNS		64
/* A pattern name the console writes nowhere: what a row keeps while the flush doesn't send it */
#define SENTINEL		0x1234
/* Rows: never written since the first flush; written with TEXT before it; for the late writes */
#define ROW_BLANK		27
#define ROW_TEXT		2
#define ROW_SENTINEL_MID	10
#define ROW_SENTINEL_END	29
#define ROW_LATE_BELOW		20
#define ROW_LATE_ABOVE		0
#define TEXT			"LATE"

static const char *_device;

static volatile uint16_t *
_row(uint32_t row)
{
	return (volatile uint16_t *)(PAGE_ADDRESS + (row * PAGE_COLUMNS * sizeof(uint16_t)));
}

static void
_row_fill(uint32_t row, uint16_t name)
{
	for (uint32_t i = 0; i < PAGE_COLUMNS; i++) {
		_row(row)[i] = name;
	}
}

static void
_row_copy(uint32_t row, uint32_t from)
{
	for (uint32_t i = 0; i < PAGE_COLUMNS; i++) {
		_row(row)[i] = _row(from)[i];
	}
}

static bool
_row_equals(uint32_t row, uint32_t other)
{
	for (uint32_t i = 0; i < PAGE_COLUMNS; i++) {
		if (_row(row)[i] != _row(other)[i]) {
			return false;
		}
	}

	return true;
}

static bool
_row_holds(uint32_t row, uint16_t name)
{
	for (uint32_t i = 0; i < PAGE_COLUMNS; i++) {
		if (_row(row)[i] != name) {
			return false;
		}
	}

	return true;
}

static void
_check(const char *name, bool ok)
{
	printf("%s %s %s\n", ok ? "ok" : "FAIL", _device, name);
}

static void
_text_at(uint32_t row, const char *text)
{
	dbgio_printf("\x1b[%u;1H%s", (unsigned int)(row + 1), text);
}

/* The transfer of the flush has ended: the asynchronous device's in the V-blank-in, the synchronous one's at once */
static void
_frame_end(void)
{
	scu_dma_transfer_wait(2);
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_device_run(dbgio_dev_t device, const char *name, bool async)
{
	_device = name;

	dbgio_dev_default_init(device);
	dbgio_dev_font_load();
	dbgio_puts("\x1b[H\x1b[2J");
	_text_at(ROW_TEXT, TEXT);
	dbgio_flush();
	_frame_end();

	/* The page's rows come back as the console holds them */
	_check("first flush", !_row_holds(ROW_TEXT, _row(ROW_BLANK)[0]));

	_row_fill(ROW_SENTINEL_MID, SENTINEL);
	_row_fill(ROW_SENTINEL_END, SENTINEL);

	/* One row changes: the others are not sent */
	_text_at(1, TEXT);
	dbgio_flush();

	if (async) {
		/* Before the V blank, in a row the flush didn't send, below it */
		_text_at(ROW_LATE_BELOW, TEXT);
	}

	_frame_end();

	_check("changed row", _row_equals(1, ROW_TEXT));
	_check("sentinel between", _row_holds(ROW_SENTINEL_MID, SENTINEL));
	_check("sentinel after", _row_holds(ROW_SENTINEL_END, SENTINEL));

	if (async) {
		_check("late below", _row_equals(ROW_LATE_BELOW, ROW_TEXT));

		/* Above the rows sent: row 5 changes, row 0 is written before the V blank */
		_row_fill(ROW_LATE_ABOVE, SENTINEL);
		_text_at(5, TEXT);
		dbgio_flush();
		_text_at(ROW_LATE_ABOVE, TEXT);
		_frame_end();

		_check("sent row", _row_equals(5, ROW_TEXT));
		_check("late above", _row_equals(ROW_LATE_ABOVE, ROW_TEXT));
	}

	/* A clear blanks what was written */
	dbgio_puts("\x1b[H\x1b[2J");
	dbgio_flush();
	_frame_end();

	_check("clear", _row_equals(1, ROW_BLANK) && _row_equals(ROW_TEXT, ROW_BLANK) &&
	    _row_equals(5, ROW_BLANK) && _row_equals(ROW_LATE_BELOW, ROW_BLANK));
	_check("sentinel kept by the clear", _row_holds(ROW_SENTINEL_END, SENTINEL));

	/* Nothing changed: nothing is sent */
	_row_fill(1, SENTINEL);
	dbgio_flush();
	_frame_end();

	_check("nothing changed", _row_holds(1, SENTINEL));

	_row_copy(1, ROW_BLANK);
	_row_copy(ROW_SENTINEL_MID, ROW_BLANK);
	_row_copy(ROW_SENTINEL_END, ROW_BLANK);

	dbgio_dev_deinit();
}

int
main(void)
{
	dbgio_init();

	_device_run(DBGIO_DEV_VDP2, "sync", false);
	_device_run(DBGIO_DEV_VDP2_ASYNC, "async", true);

	/* The last screen: a row the flush sends and one printed between it and the V blank */
	_device = "frame";
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts("\x1b[H\x1b[2J");
	dbgio_flush();
	_frame_end();
	_text_at(3, "SENT BY THE FLUSH");
	dbgio_flush();
	_text_at(ROW_LATE_BELOW, "PRINTED BEFORE THE V BLANK");
	_frame_end();

	printf("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 16));
	vdp2_tvmd_display_set();
}
