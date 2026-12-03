/**
 *    Name:         main.c
 *    Description:  The field's length in master SH-2 cycles (#197), measured as the timing sample measures time:
 *                  the FRT at phi/32 summed over FIELDS VBLANK-INs, in the 320 mode the BIOS leaves, or in 352 mode
 *                  when FIELD_LENGTH_352 is defined (the field_length_352 disc). Measured twice: polling TVSTAT, as
 *                  #197's photos were, and reading the FRT first thing in VBLANK-IN's interrupt with the master
 *                  asleep (#241). The results go on the screen, for a person at a console, and through stdout (the
 *                  master's SCI).
 *    Version:      0.3.0
 *    Created:      26-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The control is the native emulator, whose field is the bus's 263 lines of 1708 or 1820 cycles (system_bus.h),
 *    so a reading on the console is the console's field. The 352 mode is the clock the BIOS's clock change routine
 *    sets (SMPC User's Manual ST-169-R1 p. 30: CKCHG352 is issued through the boot ROM, and leaves VDP1, VDP2, SCU
 *    and SCSP as at power on): vdp2_tvmd_display_res_set calls it in user_init, before the display is set up, as
 *    sh2_exceptions does, the disc the console already ran in 352 mode (#161).
 *
 *    Why two measurements (#241): a sum of FIELDS fields is the last read less the first, so what it measures is the
 *    field plus the difference between the two reads' delays after their VBLANK-IN. Polling, that delay is not
 *    fixed: VBLANK-IN's interrupt (vdp_sync's handler) is taken when the TVSTAT read in progress ends, 0 to about 50
 *    cycles after the request on the native, and the start's wait (out of line) and the loop's (inlined) are not
 *    the same code; where the code sits moved the sum by up to two ticks on the native with nothing measured
 *    changing. In the interrupt the FRT is read before anything else, the same path at every field, and the
 *    master sleeps with no other interrupt unmasked, so no instruction is in progress when the request comes and
 *    the two delays are one. The polled sum stays as the control: the one #197's photos give.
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

// Code the measurement doesn't run, to move what follows it (#241): field_length.py --pad builds the discs with it,
// and a sum that moved with it would measure where the code sits. Nothing calls it: main reads its address once,
// before measuring, so the link's --gc-sections keeps it.
#ifdef FIELD_LENGTH_PAD
#define FIELD_LENGTH_PAD_ASM(n)	".rept " STRINGIFY(n) "\n\tnop\n\t.endr"
static void __noinline
_field_length_pad(void)
{
	__asm__ volatile (FIELD_LENGTH_PAD_ASM(FIELD_LENGTH_PAD));
}

static void (* volatile _field_length_pad_ref)(void) = _field_length_pad;
#define FIELD_PAD		FIELD_LENGTH_PAD
#else
#define FIELD_PAD		0
#endif

// The FRT ticks over FIELDS fields, polling TVSTAT for each VBLANK-IN: #197's measurement.
static uint32_t
field_ticks_polled(void)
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

// The interrupt's count: the VBLANK-INs taken, the FRT at the last one, and the ticks summed from the one at
// SETTLE_FIELDS to the one FIELDS later.
static volatile uint32_t _irq_fields;
static volatile uint16_t _irq_last;
static volatile uint32_t _irq_ticks;

// vdp_sync's VBLANK-IN handler calls it: the FRT is read before any branch, so every field's read is the same path.
static void
_vblank_in(void *work __unused)
{
	const uint16_t now = cpu_frt_count_get();
	const uint32_t field = _irq_fields;

	if ((field > SETTLE_FIELDS) && (field <= (SETTLE_FIELDS + FIELDS))) {
		_irq_ticks += (uint16_t)(now - _irq_last);
	}

	_irq_last = now;
	_irq_fields = field + 1;
}

// The FRT ticks over FIELDS fields, read in VBLANK-IN's interrupt with the master asleep (#241).
static uint32_t
field_ticks_irq(void)
{
	cpu_frt_init(FRT_DIVISOR);

	_irq_fields = 0;
	_irq_ticks = 0;

	const scu_ic_mask_t mask = scu_ic_mask_get();

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	// VBLANK-IN is the only SCU interrupt while measuring: one that came just before it would leave the master awake
	// when the request comes. The FRT's own interrupts are off (cpu_frt_init clears TIER's enables).
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~SCU_IC_MASK_VBLANK_IN);

	// The interrupt ends each sleep; the last field counted is SETTLE_FIELDS + FIELDS.
	while (_irq_fields <= (SETTLE_FIELDS + FIELDS)) {
		cpu_instr_sleep();
	}

	scu_ic_mask_set(mask);
	vdp_sync_vblank_in_clear();

	return _irq_ticks;
}

// Cycles a field, times 100, rounded: ticks * 32 * 100 / FIELDS fits in 64 bits (ticks under 9 million at PAL).
static uint32_t
cycles_x100_get(uint32_t ticks)
{
	return (uint32_t)(((uint64_t)ticks * FRT_CYCLES_PER_TICK * 100 + FIELDS / 2) / FIELDS);
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	// The display goes on before measuring: the fields are counted by TVSTAT's VBLANK, which reads 1 all the time with
	// the display off (the timing sample's note).
	vdp2_sync();
	vdp2_sync_wait();

#ifdef FIELD_LENGTH_PAD
	(void)_field_length_pad_ref;
#endif

	const uint32_t polled = field_ticks_polled();
	const uint32_t ticks = field_ticks_irq();
	const uint8_t rate = vdp2_tvmd_refresh_rate_get();

	const uint32_t cycles_x100 = cycles_x100_get(ticks);
	const uint32_t polled_x100 = cycles_x100_get(polled);

	dbgio_printf(AT(2, 2) "field length 0.3.0, %u Hz, %u mode, pad %u", (unsigned int)rate, (unsigned int)FIELD_MODE,
	    (unsigned int)FIELD_PAD);
	dbgio_printf(AT(4, 2) "%u fields, FRT ticks (phi/32)", (unsigned int)FIELDS);
	dbgio_printf(AT(6, 2) "interrupt: %lu", (unsigned long)ticks);
	dbgio_printf(AT(7, 2) "  %lu.%02lu cycles a field", (unsigned long)(cycles_x100 / 100),
	    (unsigned long)(cycles_x100 % 100));
	dbgio_printf(AT(9, 2) "polled:    %lu", (unsigned long)polled);
	dbgio_printf(AT(10, 2) "  %lu.%02lu cycles a field", (unsigned long)(polled_x100 / 100),
	    (unsigned long)(polled_x100 % 100));
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("field_length: rate %u mode %u fields %u ticks %lu cycles_x100 %lu polled %lu\n", (unsigned int)rate,
	    (unsigned int)FIELD_MODE, (unsigned int)FIELDS, (unsigned long)ticks, (unsigned long)cycles_x100,
	    (unsigned long)polled);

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
