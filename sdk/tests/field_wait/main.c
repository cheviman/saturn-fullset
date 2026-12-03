/**
 *    Name:         main.c
 *    Description:  vdp2_tvmd_vblank_in_next_wait with the display off (#416): TVSTAT's VBLANK bit, the V counter and
 *                  the fields the wait counts, by the master's FRT, with the display on and off. For the console it
 *                  shows its figures on the screen; sdk/tests/field_wait.py runs it on the native emulator and reads
 *                  the same lines from the SCI.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    With DISP 0 TVSTAT's VBLANK always reads 1 (ST-058-R2, TVSTAT, p.21), so the flag marks no field. The steps:
 *
 *      1  the display on: TVSTAT's VBLANK and the V counter sampled for SAMPLE_TICKS (the control of step 2), and
 *         the FRT ticks of TEST_FIELDS fields counted by the wait;
 *      2  the display off (TVMD written by hand): the same samples. Read without the wait, so they reach the screen
 *         whatever the wait does;
 *      3  the display on again: steps 1 and 2 on the screen, held HOLD_TICKS_PHASES times for the photo;
 *      4  the display off: the FRT ticks of TEST_FIELDS fields counted by the wait;
 *      5  the display on: that figure on the screen.
 *
 *    The control (CMakeLists.txt) is this program with FIELD_WAIT_CONTROL, whose wait is the one Janus had before
 *    #416, written out here: it counts no field with the display off.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <cpu/perf.h>

// The fields each wait counts: over five of FRC's wraps at phi/8, so an interval that lost one shows.
#define TEST_FIELDS		6
// How long TVSTAT and the V counter are sampled, in FRT ticks at phi/8: about two NTSC fields in 320 mode (a field
// is about 56,000 ticks), so each is seen through more than a whole field.
#define SAMPLE_TICKS		112000UL
// The photo's time between steps 3 and 4, in SAMPLE_TICKS: about 3 s.
#define HOLD_TICKS_PHASES	90

// TVMD's DISP, bit 15 (ST-058-R2, TVMD, p.16).
#define TVMD_DISP		0x8000
// TVSTAT's VBLANK, bit 3 (ST-058-R2, TVSTAT, p.21).
#define TVSTAT_VBLANK		0x0008

// The first line of the V blank in the 224-line mode this program sets: the V counter counts the display's lines
// from 0 (ST-058-R2, VCNT, p.24).
#define DISPLAY_LINES		224

typedef struct {
	uint32_t samples;
	/// Samples with TVSTAT's VBLANK at 1.
	uint32_t vblank;
	/// Samples with the V counter at DISPLAY_LINES or past it.
	uint32_t blank_lines;
	/// Times the V counter read less than the sample before: once a field when it runs.
	uint32_t wraps;
	uint16_t vcnt_min;
	uint16_t vcnt_max;
} samples_t;

static void _samples_take(samples_t *samples);
static void _samples_print(unsigned int row, const char *name, const samples_t *samples);
static uint32_t _fields_ticks(void);
static void _display_write(bool on);
static void _screen_commit(void);

static void
_wait(uint32_t count)
{
#ifdef FIELD_WAIT_CONTROL
	// vdp2_tvmd_vblank_in_next_wait as it was before #416.
	for (uint32_t i = 0; i < count; i++) {
		if (vdp2_tvmd_display()) {
			vdp2_tvmd_vblank_out_wait();
		}

		vdp2_tvmd_vblank_in_wait();
	}
#else
	vdp2_tvmd_vblank_in_next_wait(count);
#endif
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_screen_commit();

	cpu_perf_init();

	samples_t on;
	samples_t off;

	// Step 1.
	_samples_take(&on);
	const uint32_t on_ticks = _fields_ticks();

	// Step 2.
	_display_write(false);
	_samples_take(&off);

	// Step 3.
	_display_write(true);

	dbgio_printf("\x1b[H\x1b[2J");
	dbgio_printf("\x1b[2;2Hfield wait 0.1.0, %u fields, FRT phi/8", (unsigned int)TEST_FIELDS);
	_samples_print(4, "on ", &on);
	_samples_print(7, "off", &off);
	dbgio_printf("\x1b[10;2Hon  wait %lu", (unsigned long)on_ticks);
	dbgio_printf("\x1b[11;2Hoff wait ...");
	_screen_commit();

	for (uint32_t i = 0; i < HOLD_TICKS_PHASES; i++) {
		samples_t unused;

		_samples_take(&unused);
	}

	// Step 4.
	_display_write(false);
	const uint32_t off_ticks = _fields_ticks();

	// Step 5.
	_display_write(true);

	dbgio_printf("\x1b[11;2Hoff wait %lu", (unsigned long)off_ticks);
	_screen_commit();

	printf("wait %lu %lu\n", (unsigned long)on_ticks, (unsigned long)off_ticks);
	printf("done\n");

	while (true) {
	}
}

static void
_samples_take(samples_t *samples)
{
	*samples = (samples_t){ .vcnt_min = UINT16_MAX };

	uint16_t last = 0;
	const uint32_t start = cpu_perf_count_get();

	while ((cpu_perf_count_get() - start) < SAMPLE_TICKS) {
		// The V counter as latched by a read of EXTEN (ST-058-R2, EXTEN, p.19).
		vdp2_tvmd_extern_latch();

		const uint16_t vcnt = vdp2_tvmd_vcount_get();

		samples->samples++;

		if ((vdp2_tvmd_tvstat_get() & TVSTAT_VBLANK) != 0) {
			samples->vblank++;
		}

		if (vcnt >= DISPLAY_LINES) {
			samples->blank_lines++;
		}

		if (vcnt < last) {
			samples->wraps++;
		}

		if (vcnt < samples->vcnt_min) {
			samples->vcnt_min = vcnt;
		}

		if (vcnt > samples->vcnt_max) {
			samples->vcnt_max = vcnt;
		}

		last = vcnt;
	}
}

// On the screen and, the same figures, on the SCI.
static void
_samples_print(unsigned int row, const char *name, const samples_t *samples)
{
	dbgio_printf("\x1b[%u;2H%s VBLANK 1 in %lu of %lu", row, name, (unsigned long)samples->vblank,
	    (unsigned long)samples->samples);
	dbgio_printf("\x1b[%u;2H    VCNT %u-%u wraps %lu blank %lu", row + 1, (unsigned int)samples->vcnt_min,
	    (unsigned int)samples->vcnt_max, (unsigned long)samples->wraps, (unsigned long)samples->blank_lines);

	printf("samples %s %lu %lu %u %u %lu %lu\n", name, (unsigned long)samples->vblank,
	    (unsigned long)samples->samples, (unsigned int)samples->vcnt_min, (unsigned int)samples->vcnt_max,
	    (unsigned long)samples->wraps, (unsigned long)samples->blank_lines);
}

// The FRT ticks of TEST_FIELDS fields, from one end of the wait to the end of the next.
static uint32_t
_fields_ticks(void)
{
	cpu_perf_t perf;

	_wait(1);

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	_wait(TEST_FIELDS);
	cpu_perf_stop(&perf);

	return cpu_perf_ticks_get(&perf);
}

// TVMD written by hand: DISP alone changes, at once, whatever vdp2_sync would do and whatever the V blank's flag.
static void
_display_write(bool on)
{
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	const uint16_t tvmd = vdp2_ioregs->tvmd & ~TVMD_DISP;

	vdp2_ioregs->tvmd = tvmd | (on ? TVMD_DISP : 0);
}

static void
_screen_commit(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}
