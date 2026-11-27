/**
 *    Name:         main.c
 *    Description:  The field's length in master SH-2 cycles (#197), measured as the timing sample measures time:
 *                  the FRT at phi/32 summed over FIELDS VBLANK-INs, in the 320 mode the BIOS leaves, or in 352 mode
 *                  when FIELD_LENGTH_352 is defined (the field_length_352 disc). The result goes on the screen, for a
 *                  person at a console, and through stdout (the master's SCI).
 *    Version:      0.2.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The control is the native emulator, whose field is a constant it was given (headless.cpp: 447,443 cycles in
 *    NTSC, 537,482 in PAL), so a reading on the console is the console's field. The 352 mode is the clock the BIOS's
 *    clock change routine sets (SMPC User's Manual ST-169-R1 p. 30: CKCHG352 is issued through the boot ROM, and
 *    leaves VDP1, VDP2, SCU and SCSP as at power on): vdp2_tvmd_display_res_set calls it in user_init, before the
 *    display is set up, as sh2_exceptions does, the disc the console already ran in 352 mode (#161).
 */

#include <stdio.h>

#include <janus.h>

// The FRT is a 16-bit counter: at phi/32 it wraps every 65,536 * 32 cycles, about 78 ms at NTSC 320's clock, longer
// than a PAL field (20 ms), so reading it once a field never misses a wrap; the uint16_t subtraction takes the one.
#define FRT_DIVISOR		CPU_FRT_CLOCK_DIV_32
#define FRT_CYCLES_PER_TICK	32

// Fields summed: 600 is 10 s at 60 Hz, 12 s at 50 Hz, and a tick's 32 cycles over 600 fields is 0.053 cycles a field.
#define FIELDS			600

// Fields waited before measuring, so the BIOS's hand-over and the first sync are past.
#define SETTLE_FIELDS		10

// The mode measured: its horizontal resolution, which picks the clock (VDP2 manual ST-058-R2: 320 and 352 dots).
#ifdef FIELD_LENGTH_352
#define FIELD_HORZ		VDP2_TVMD_HORZ_NORMAL_B
#define FIELD_MODE		352
#else
#define FIELD_HORZ		VDP2_TVMD_HORZ_NORMAL_A
#define FIELD_MODE		320
#endif

// The console's cursor escape, ESC [ row ; col H, as in the hello sample.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// The cycles a field takes, times 100, from FIELDS fields' FRT ticks.
static uint32_t
field_ticks(void)
{
	cpu_frt_init(FRT_DIVISOR);

	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	uint16_t last = cpu_frt_count_get();
	uint32_t ticks = 0;

	for (uint32_t f = 0; f < FIELDS; f++) {
		vdp2_tvmd_vblank_in_next_wait(1);

		const uint16_t now = cpu_frt_count_get();

		ticks += (uint16_t)(now - last);
		last = now;
	}

	return ticks;
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// The display goes on before measuring: vdp2_tvmd_vblank_in_next_wait waits for the end of a VBLANK only while
	// the display is on (the timing sample's note).
	vdp2_sync();
	vdp2_sync_wait();

	const uint32_t ticks = field_ticks();
	const uint8_t rate = vdp2_tvmd_refresh_rate_get();

	// Cycles a field, times 100, rounded: ticks * 32 * 100 / FIELDS fits in 32 bits (ticks under 9 million at PAL).
	const uint64_t cycles_x100 = ((uint64_t)ticks * FRT_CYCLES_PER_TICK * 100 + FIELDS / 2) / FIELDS;

	dbgio_printf(AT(2, 2) "field length, %u Hz, %u mode", (unsigned int)rate, (unsigned int)FIELD_MODE);
	dbgio_printf(AT(4, 2) "%u fields: %lu FRT ticks (phi/32)", (unsigned int)FIELDS, (unsigned long)ticks);
	dbgio_printf(AT(6, 2) "%lu.%02lu cycles a field", (unsigned long)(cycles_x100 / 100),
	    (unsigned long)(cycles_x100 % 100));
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("field_length: rate %u mode %u fields %u ticks %lu cycles_x100 %lu\n", (unsigned int)rate,
	    (unsigned int)FIELD_MODE, (unsigned int)FIELDS, (unsigned long)ticks, (unsigned long)cycles_x100);

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, FIELD_HORZ, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
