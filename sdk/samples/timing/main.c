/**
 *    Name:         main.c
 *    Description:  The timing sample (#37): asks Janus for the refresh rate, measures one second of fields
 *                  with the CPU's free-running timer, and paints the back screen with the verdict.
 *    Version:      0.1.2
 *    Created:      18-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// The FRT is a 16-bit counter. At phi/32 (about 840 ticks per ms) it wraps every ~78 ms, longer than a
// PAL field (20 ms), so reading it once per field never misses a wrap; at phi/8 it wraps every ~19.5 ms,
// under a PAL field. The uint16_t subtraction absorbs the one wrap.
#define FRT_DIVISOR		CPU_FRT_CLOCK_DIV_32

// What expected-ntsc.json and expected-pal.json check: change one, change the others.
#define COLOR_PAL_OK		RGB1555(1, 0, 31, 0)
#define COLOR_NTSC_OK		RGB1555(1, 0, 0, 31)
#define COLOR_SWAPPED		RGB1555(1, 31, 0, 0)
#define COLOR_NEITHER		RGB1555(1, 31, 31, 31)

// One field either way: the loop stops at the first field boundary past one second, and the FRT's 1 ms
// counts are rounded values of the CPU clock, so a console a fraction of a hertz off reads one field more
// or less.
#define FIELD_WINDOW		1

// The console's cursor escape, ESC [ row ; col H, as in the hello sample.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// An NTSC field is 449,204 cycles in 320 mode (#197, measured on a US Model 2, 26-11-2026: 263 lines of 1708), so
// the second (26,880,000 cycles at 840 counts a millisecond, 59.84 fields) ends on the 60th field. The native reads
// 60 with the US BIOS and 50 with the European one since #197 (27-11-2026); before it read 61, its field a constant
// 447,443 cycles and its CPU running past each segment. Before #73 both emulators' FRT counted one cycle per
// instruction and read 97 and 79.
//? PAL's field is not measured on a console: 313 lines of 1708 cycles read 50.
static uint32_t
fields_in_one_second(void)
{
	cpu_frt_init(FRT_DIVISOR);

	const uint32_t ticks_1s = 1000UL * cpu_frt_count_1ms_get();

	// Start on a field boundary.
	vdp2_tvmd_vblank_in_next_wait(1);

	uint16_t last = cpu_frt_count_get();
	uint32_t elapsed = 0;
	uint32_t fields = 0;

	while (elapsed < ticks_1s) {
		vdp2_tvmd_vblank_in_next_wait(1);

		const uint16_t now = cpu_frt_count_get();

		elapsed += (uint16_t)(now - last);
		last = now;
		fields++;
	}

	return fields;
}

static bool
fields_near(uint32_t fields, uint32_t rate)
{
	return (fields + FIELD_WINDOW >= rate) && (fields <= rate + FIELD_WINDOW);
}

static rgb1555_t
verdict_color(uint8_t rate, uint32_t fields)
{
	const uint32_t other = (rate == 50) ? 60 : 50;

	if (fields_near(fields, rate)) {
		return (rate == 50) ? COLOR_PAL_OK : COLOR_NTSC_OK;
	}

	if (fields_near(fields, other)) {
		return COLOR_SWAPPED;
	}

	return COLOR_NEITHER;
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// The display goes on before measuring: vdp2_tvmd_vblank_in_next_wait waits for the end of a VBLANK
	// only while the display is on, and with it off every call made inside a VBLANK returns at once.
	vdp2_sync();
	vdp2_sync_wait();

	const uint32_t fields = fields_in_one_second();
	const uint8_t rate = vdp2_tvmd_refresh_rate_get();

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), verdict_color(rate, fields));

	// The text sits in rows 1-3 (y 0-23), which the expected files leave out: it is for a person
	// looking at a console.
	dbgio_printf(AT(2, 2) "refresh %u Hz, measured %u fields/s", (unsigned int)rate, (unsigned int)fields);

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
