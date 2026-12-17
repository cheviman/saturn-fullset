/*
 * Name:         ocrs.c
 * Description:  OCRA and OCRB share one address, and TOCR's OCRS picks the one it reaches (SH7604 hardware manual
 *               11.2.7, p. 303; 11.2, p. 297, note 2) (#854). Here the watchdog's interval interrupt calls
 *               cpu_frt_ocb_set with a new count every 384 to 512 cycles while main code calls cpu_frt_oca_set with
 *               a new count in a loop, and after each call reads both registers, TOCR's two output levels and TIER's
 *               two compare enables with interrupts masked. A count in the wrong register, or a bit the other
 *               function set and this one wrote over, is counted. The two functions' counts never meet: OCRA's are
 *               8000H and over, OCRB's under it and never 0.
 *               Built as frt_ocrs_old it links old_cpu_frt.c, the two functions as they were at 6365bf5c, the select
 *               outside the mask: the control, which has to count wrong registers.
 *
 *               The lines, on the master's SCI:
 *                 "ocrs <wrong> <lost> <ran> <interrupts>"  passes with a count in the wrong register, passes with
 *                                            a TOCR or TIER bit lost, the passes, and the handler's interrupts, hex
 *                 "done"
 * Version:      0.1.0
 * Created:      17-12-2026
 * Modified:     17-12-2026
 * Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

// The passes of main code's loop.
#define PASSES		0x8000U
// OCRA's counts have this bit set and OCRB's don't, so a count in the wrong register is never the right one.
#define OCRA_BIT	0x8000U
// OCRB's counts are never 0: cpu_frt_ocb_set writes no count for 0.
#define OCRB_ONE	0x0001U
// TOCR's OCRS (0 OCRA, 1 OCRB) and its two output levels, OLVLA and OLVLB, which cpu_frt_oca_set and cpu_frt_ocb_set
// leave at 1 when given a count and a handler (11.2.7, p. 303).
#define TOCR_OCRS	0x10U
#define TOCR_OLVLA	0x02U
#define TOCR_OLVLB	0x01U
// TIER's OCIAE and OCIBE, the two compare match interrupts' enables, which they turn on (11.2.4, p. 300).
#define TIER_OCIAE	0x08U
#define TIER_OCIBE	0x04U
// The handler's priority, the count of the program's pause and the watchdog's jitter, as main.c's (#837): the
// period 384 to 512 cycles, so that the interrupt does not keep to one point of the loop.
#define WDT_PRIORITY	8U
#define PAUSE_MASK	7U
#define WDT_JITTER	63U

static volatile uint32_t _interrupts;
// What the handler last gave OCRB, written once cpu_frt_ocb_set has returned; 0 before its first call.
static volatile uint16_t _ocrb_count;
static uint32_t _wrong;
static uint32_t _lost;

static volatile cpu_ioregs_t * const _ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

// The next value of a 16-bit LFSR.
static uint16_t
_lfsr_next(uint16_t lfsr)
{
	return (lfsr >> 1) ^ (-(lfsr & 1U) & 0xB400U);
}

// Both compare match interrupts run this: the counts are random, so FRC meets them now and then.
static void
_oc_handler(void)
{
}

// The handler under test: OCRB, a new count each time.
static void
_wdt_handler(void)
{
	static uint16_t lfsr = 0x1D2C;
	static uint16_t count = 0x4321;

	lfsr = _lfsr_next(lfsr);
	cpu_wdt_count_set(lfsr & WDT_JITTER);

	count = _lfsr_next(count);

	const uint16_t ocrb = (count & ~OCRA_BIT) | OCRB_ONE;

	cpu_frt_ocb_set(ocrb, _oc_handler);

	_ocrb_count = ocrb;
	_interrupts++;
}

// 0 to PAUSE_MASK passes, from a 16-bit LFSR.
static void
_pause(void)
{
	static uint16_t lfsr = 0xACE1;

	lfsr = _lfsr_next(lfsr);

	for (uint32_t i = lfsr & PAUSE_MASK; i > 0; i--) {
		cpu_instr_nop();
	}
}

// One of the two registers, selected through OCRS; the caller masks interrupts. Their reads don't go through TEMP
// (11.3, p. 304).
static uint16_t
_ocr_read(uint8_t tocr)
{
	_ioregs->tocr = tocr;

	const uint8_t high = _ioregs->ocrah;
	const uint8_t low = _ioregs->ocral;

	return (high << 8) | low;
}

static void
_check(uint16_t ocra_count)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	const uint8_t tocr = _ioregs->tocr;
	const uint8_t tier = _ioregs->tier;
	const uint16_t ocra = _ocr_read(tocr & ~TOCR_OCRS);
	const uint16_t ocrb = _ocr_read(tocr | TOCR_OCRS);
	_ioregs->tocr = tocr;
	const uint16_t ocrb_count = _ocrb_count;

	cpu_intc_mask_set(mask);

	if ((ocra != ocra_count) || ((ocrb_count != 0) && (ocrb != ocrb_count))) {
		_wrong++;
	}

	/* OCRB's bits only once the handler has set it once */
	const uint8_t tocr_bits = (ocrb_count != 0) ? (TOCR_OLVLA | TOCR_OLVLB) : TOCR_OLVLA;
	const uint8_t tier_bits = (ocrb_count != 0) ? (TIER_OCIAE | TIER_OCIBE) : TIER_OCIAE;

	if (((tocr & tocr_bits) != tocr_bits) || ((tier & tier_bits) != tier_bits)) {
		_lost++;
	}
}

int
main(void)
{
	cpu_wdt_init(CPU_WDT_CLOCK_DIV_2);
	cpu_wdt_interrupt_priority_set(WDT_PRIORITY);
	cpu_wdt_timer_mode_set(CPU_WDT_MODE_INTERVAL, _wdt_handler);
	cpu_wdt_count_set(0);
	cpu_intc_mask_set(0);
	cpu_wdt_enable();

	uint16_t lfsr = 0x5A3C;

	for (uint32_t i = 0; i < PASSES; i++) {
		_pause();

		lfsr = _lfsr_next(lfsr);

		const uint16_t ocra_count = lfsr | OCRA_BIT;

		cpu_frt_oca_set(ocra_count, _oc_handler);

		_check(ocra_count);
	}

	cpu_wdt_disable();

	const uint32_t interrupts = _interrupts;

	cpu_frt_oca_clear();
	cpu_frt_ocb_clear();

	printf("ocrs %08lX %08lX %08lX %08lX\n", (unsigned long)_wrong, (unsigned long)_lost, (unsigned long)PASSES,
	    (unsigned long)interrupts);
	printf("done\n");

	while (true) {
	}

	return 0;
}
