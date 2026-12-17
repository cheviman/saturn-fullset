/*
 * Name:         main.c
 * Description:  The FRT's shared TEMP register (#837). FRC, OCRA, OCRB and ICR are 16-bit registers on an 8-bit
 *               bus: FRC and ICR are read, and FRC, OCRA and OCRB written, as two bytes through one TEMP register
 *               (SH7604 hardware manual, 11.3, p. 304). A read of FRC's upper byte puts its lower byte in TEMP, so a
 *               handler that reads FRC between a program's two accesses changes what the second one takes or puts.
 *               Here the watchdog's interval interrupt reads FRC every 512 cycles while the program reads FRC and
 *               ICR and writes FRC, OCRA and OCRB with Janus's functions, and the values that come out wrong are
 *               counted. Built with FRT_TEMP_UNMASKED the program makes the same byte accesses itself with no
 *               interrupt mask: the control, which has to count wrong values in every case.
 *
 *               The lines, on the master's SCI:
 *                 "capture <icf>"            1 when the master's input capture loaded ICR
 *                 "case <n> <wrong> <ran> <interrupts>"  the case (0 get, 1 set, 2 icr, 3 ocra, 4 ocrb), its wrong
 *                                            values, its passes and the handler's interrupts during it, hex
 *                 "done"
 * Version:      0.1.0
 * Created:      16-12-2026
 * Modified:     16-12-2026
 * Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

// The passes of each case.
#define PASSES		0x8000U
// What case 1 writes to FRC, and how far past it the read that follows may find the count: the write and the read
// are a few instructions, and the watchdog's handler between them well under this at phi/8.
#define SET_VALUE	0x1200U
#define SET_SLACK	0x0100U
// What cases 3 and 4 write to OCRA and OCRB.
#define OC_VALUE	0x5A3CU
// FTCSR's ICF, the input capture flag (SH7604 hardware manual, 11.2.5, p. 301).
#define FTCSR_ICF	0x80U
// The handler's priority and the count of the program's pause: 0 to this many passes of an empty loop, so that the
// interrupt does not keep to one point of a case's loop.
#define WDT_PRIORITY	8U
#define PAUSE_MASK	7U
// Where the watchdog starts counting again, 0 to this much, so that its period (384 to 512 cycles) is no whole
// number of FRC's ticks: left at 0, the period is 64 ticks at phi/8 and FRC is the same modulo 64 at every interrupt,
// which left case 0 with no read across a carry of FRC's lower byte.
#define WDT_JITTER	63U

#define CASES		5U

static volatile uint32_t _interrupts;
static volatile uint16_t _handler_count;
static uint32_t _wrong[CASES];
static uint32_t _taken[CASES];

static volatile cpu_ioregs_t * const _ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

// The next value of a 16-bit LFSR.
static uint16_t
_lfsr_next(uint16_t lfsr)
{
	return (lfsr >> 1) ^ (-(lfsr & 1U) & 0xB400U);
}

// The handler every case is read against: it reads FRC, which puts FRC's lower byte in TEMP.
static void
_wdt_handler(void)
{
	static uint16_t lfsr = 0x1D2C;

	lfsr = _lfsr_next(lfsr);
	cpu_wdt_count_set(lfsr & WDT_JITTER);

	_handler_count = cpu_frt_count_get();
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

static uint16_t
_count_get(void)
{
#ifdef FRT_TEMP_UNMASKED
	const uint8_t high = _ioregs->frch;
	const uint8_t low = _ioregs->frcl;

	return (high << 8) | low;
#else
	return cpu_frt_count_get();
#endif
}

static void
_count_set(uint16_t count)
{
#ifdef FRT_TEMP_UNMASKED
	_ioregs->frch = count >> 8;
	_ioregs->frcl = count & 0xFF;
#else
	cpu_frt_count_set(count);
#endif
}

static uint16_t
_capture_get(void)
{
#ifdef FRT_TEMP_UNMASKED
	const uint8_t high = _ioregs->ficrh;
	const uint8_t low = _ioregs->ficrl;

	return (high << 8) | low;
#else
	return cpu_frt_input_capture_get();
#endif
}

// The check's own reads, masked here in both builds, so that a case counts only its own access's wrong values.
static uint16_t
_count_read(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	const uint8_t high = _ioregs->frch;
	const uint8_t low = _ioregs->frcl;
	cpu_intc_mask_set(mask);

	return (high << 8) | low;
}

static uint16_t
_capture_read(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	const uint8_t high = _ioregs->ficrh;
	const uint8_t low = _ioregs->ficrl;
	cpu_intc_mask_set(mask);

	return (high << 8) | low;
}

// Case 0: FRC only counts up, so a read lower than the one before it is wrong.
static void
_case_get(void)
{
	uint16_t before = _count_get();

	for (uint32_t i = 0; i < PASSES; i++) {
		_pause();

		const uint16_t now = _count_get();

		if ((uint16_t)(now - before) >= 0x8000U) {
			_wrong[0]++;
		}
		before = now;
	}
}

// Case 1: what FRC counts on from after a write.
static void
_case_set(void)
{
	for (uint32_t i = 0; i < PASSES; i++) {
		_pause();
		_count_set(SET_VALUE);

		if ((uint16_t)(_count_read() - SET_VALUE) >= SET_SLACK) {
			_wrong[1]++;
		}
	}
}

// Case 2: ICR holds one capture, the master's own notification's, so every read has to give it.
static void
_case_icr(void)
{
	_ioregs->ftcsr &= ~FTCSR_ICF;
	cpu_dual_master_notify();
	// The capture comes with the write on its way out: FRC's wait here is far more than it takes.
	for (uint32_t i = 0; (i < 0x100) && ((_ioregs->ftcsr & FTCSR_ICF) == 0); i++) {
	}
	printf("capture %08lX\n", (unsigned long)((_ioregs->ftcsr & FTCSR_ICF) != 0));

	const uint16_t captured = _capture_read();

	for (uint32_t i = 0; i < PASSES; i++) {
		_pause();

		if (_capture_get() != captured) {
			_wrong[2]++;
		}
	}
}

static void
_oc_handler(void)
{
}

// Cases 3 and 4: what OCRA and OCRB hold after a write. Their reads don't go through TEMP (11.3, p. 304), and
// TOCR's OCRS, which cpu_frt_oca_set leaves at OCRA and cpu_frt_ocb_set at OCRB, picks the one read here.
static void
_case_oc(uint32_t which)
{
	const bool ocb = (which == 4);

	if (ocb) {
		cpu_frt_ocb_set(OC_VALUE, _oc_handler);
	} else {
		cpu_frt_oca_set(OC_VALUE, _oc_handler);
	}

	for (uint32_t i = 0; i < PASSES; i++) {
		_pause();

#ifdef FRT_TEMP_UNMASKED
		if (ocb) {
			_ioregs->ocrbh = OC_VALUE >> 8;
			_ioregs->ocrbl = OC_VALUE & 0xFF;
		} else {
			_ioregs->ocrah = OC_VALUE >> 8;
			_ioregs->ocral = OC_VALUE & 0xFF;
		}
#else
		if (ocb) {
			cpu_frt_ocb_set(OC_VALUE, _oc_handler);
		} else {
			cpu_frt_oca_set(OC_VALUE, _oc_handler);
		}
#endif

		const uint8_t high = ocb ? _ioregs->ocrbh : _ioregs->ocrah;
		const uint8_t low = ocb ? _ioregs->ocrbl : _ioregs->ocral;

		if (((high << 8) | low) != OC_VALUE) {
			_wrong[which]++;
		}
	}

	if (ocb) {
		cpu_frt_ocb_clear();
	} else {
		cpu_frt_oca_clear();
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

	for (uint32_t which = 0; which < CASES; which++) {
		const uint32_t start = _interrupts;

		if (which == 0) {
			_case_get();
		} else if (which == 1) {
			_case_set();
		} else if (which == 2) {
			_case_icr();
		} else {
			_case_oc(which);
		}
		_taken[which] = _interrupts - start;
	}

	cpu_wdt_disable();

	for (uint32_t which = 0; which < CASES; which++) {
		printf("case %08lX %08lX %08lX %08lX\n", (unsigned long)which, (unsigned long)_wrong[which],
		    (unsigned long)PASSES, (unsigned long)_taken[which]);
	}
	printf("done\n");

	while (true) {
	}

	return 0;
}
