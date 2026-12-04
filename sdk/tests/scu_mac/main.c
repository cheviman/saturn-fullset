/**
 *    Name:         main.c
 *    Description:  The SCU interrupt entries' test (#424, #425): the main loop sums SCU_MAC_TERMS products with MAC.L
 *                  again and again and counts the sums that aren't the one made with interrupts off, while an
 *                  interrupt's handler multiplies with MUL.L: SCU timer 0's, once a frame, and then the A-Bus's
 *                  external interrupt 0, which the CD block raises when it updates the Q subcode (HIRQ's SCDQ).
 *                  Through scu_ic_ihr_set() the handler is called by an entry that keeps MACH and MACL, and no sum is
 *                  wrong; the control sets it with the BIOS's call alone, as Janus did before, and its MUL.L changes
 *                  MACL under the sums it interrupts. The results go to Mednafen's debug port, which scu_mac.py reads
 *                  with the native's --mednafen-debug.
 *                  Then IST is read with the A-Bus masked, after each Q subcode update: it must have
 *                  SCU_IC_IST_EXTERNAL_00, bit 16, and no other external bit (#434); scu_mac_ist_control takes the
 *                  name back to libyaul's numbering and must find it clear.
 *                  0.4.0: IST was read in external 00's handler, where the console has already cleared the bit: the
 *                  SH-2 taking an SCU interrupt clears its IST bit (#284, measured with sdk/tests/scu_ist).
 *    Version:      0.4.0
 *    Created:      03-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "scu_mac.h"

// The BIOS's call that sets an SCU interrupt's handler (scu/ic.h has its disassembly): the control's way.
#define BIOS_IHR_SET	0x06000300

// The SR mask that holds every interrupt off.
#define MASK_ALL	15

// The CD block's interrupt registers, from CD_BLOCK(0), and HIRQ's SCDQ bit, "Subcode Q update completed" (libyaul's
// cd-block-internal.h, which Janus keeps to itself): HIRQ's bits are cleared by writing them 0, and the SCU's external
// interrupt 0 is HIRQ and HIRQ_MASK.
//? On a console: not run. The CD block's registers are in no manual the implementation side has.
#define CD_HIRQ		0x0008
#define CD_HIRQ_MASK	0x000C
#define CD_HIRQ_SCDQ	0x0400

// IST's sixteen external bits, 16-31 (SCU User's Manual Table 2.1, p.27): the ones that aren't external 00's must stay
// clear, since nothing raises them here.
#define IST_EXTERNAL_ALL	0xFFFF0000UL

// The bit the test takes for external interrupt 00. The control is libyaul's numbering, which named IST's external bits
// from bit 31 down after Figure 3.22's callouts: its lowest-numbered name, SCU_IC_IST_EXTERNAL_01, was bit 31 (#434).
#ifdef SCU_MAC_IST_CONTROL
#define IST_EXTERNAL_00_NAMED	0x80000000UL
#else
#define IST_EXTERNAL_00_NAMED	SCU_IC_IST_EXTERNAL_00
#endif

// AIACK's bit 0: the A-Bus's interrupts take effect again (SCU User's Manual, 3.6 and Table 3.9, p.61).
#define AIACK_VALID	0x00000001

// Numbers whose products need both MACH and MACL: large, of both signs.
#define TERM_SEED	0x12345679
#define TERM_STEP	0x3B9ACA07

static int32_t _a[SCU_MAC_TERMS];
static int32_t _b[SCU_MAC_TERMS];

static volatile uint32_t _interrupts;
// volatile, so the handler's product is a MUL.L at run time, which leaves its low half in MACL.
static volatile int32_t _x = TERM_SEED;
static volatile int32_t _y = TERM_STEP;
static volatile int32_t _product;
// IST's samples with the A-Bus masked: how many rose, how many had the named bit, how many another external bit.
static uint32_t _ist_samples;
static uint32_t _ist_named;
static uint32_t _ist_other;

static void
_timer_handler(void)
{
	_product = _x * _y;
	_interrupts++;
}

static void
_external_handler(void)
{
	// The cause first, then the A-Bus's acknowledge, so the next one comes only from the next update.
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ), (uint16_t)~CD_HIRQ_SCDQ);
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	_product = _x * _y;
	_interrupts++;
}

// MACH:MACL after SCU_MAC_TERMS MAC.Ls of _a and _b, from CLRMAC: an interrupt in the loop that changes them shows.
static uint64_t
_sum(void)
{
	const int32_t *a = _a;
	const int32_t *b = _b;
	uint32_t n = SCU_MAC_TERMS;
	uint32_t high;
	uint32_t low;

	__asm__ volatile (
		"clrmac\n"
		"1:\n\t"
		"mac.l @%2+, @%3+\n\t"
		"dt %4\n\t"
		"bf 1b\n\t"
		"sts mach, %0\n\t"
		"sts macl, %1\n"
		: "=r" (high), "=r" (low), "+r" (a), "+r" (b), "+r" (n)
		:
		: "mach", "macl", "t", "memory");

	return ((uint64_t)high << 32) | low;
}

// The control's way: the same handler again, straight into the BIOS's table: no entry keeps MACH and MACL around it.
static void
_control_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr)
{
#ifdef SCU_MAC_CONTROL
	__register uint32_t * const bios_address = (uint32_t *)BIOS_IHR_SET;

	((void (*)(uint32_t, void (*)(void)))*bios_address)(vector, ihr);
#else
	(void)vector;
	(void)ihr;
#endif
}

static void
_timer_start(void)
{
	scu_timer_t0_set(_timer_handler);
	_control_set(SCU_IC_INTERRUPT_TIMER_0, _timer_handler);
	scu_timer_t0_value_set(SCU_MAC_LINE);
	scu_timer_enable();
}

static void
_timer_stop(void)
{
	scu_timer_disable();
	scu_timer_t0_set(NULL);
}

static void
_external_start(void)
{
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ), (uint16_t)~CD_HIRQ_SCDQ);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_EXTERNAL_00, _external_handler);
	_control_set(SCU_IC_INTERRUPT_EXTERNAL_00, _external_handler);
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	scu_ic_mask_chg((scu_ic_mask_t)~SCU_IC_MASK_A_BUS, SCU_IC_MASK_NONE);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_SCDQ);
}

static void
_external_stop(void)
{
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_A_BUS);
	scu_ic_ihr_clear(SCU_IC_INTERRUPT_EXTERNAL_00);
}

// Waits for one of IST's external bits to rise, at most SCU_MAC_IST_WAIT_FIELDS V-BLANK-INs: IST once it did, 0 if not
static uint32_t
_ist_external_wait(void)
{
	uint32_t fields = 0;
	bool vblank = vdp2_tvmd_vblank_in();

	for (;;) {
		const uint32_t ist = MEMORY_READ(32, SCU(IST));

		if ((ist & IST_EXTERNAL_ALL) != 0) {
			return ist;
		}

		const bool now = vdp2_tvmd_vblank_in();

		if (now && !vblank && (++fields >= SCU_MAC_IST_WAIT_FIELDS)) {
			return 0;
		}
		vblank = now;
	}
}

// #434's name, read where the console leaves the bit: with the A-Bus masked in IMS (as _external_stop leaves it), a Q
// subcode update raises IST's bit and nothing takes it (a masked source's bit rises and stays: sdk/tests/scu_ist on the
// console, #284). In the handler it can't be read: the SH-2 taking the interrupt clears it. Each sample resets the
// external bits with a 0 (Table 3.8, p.59) so that the next one is a new rise. The bulletin's item 07 forbids writing
// IST, as a rise near the write is sometimes lost (#457): such a sample only waits for the next update.
static void
_ist_sample(void)
{
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ), (uint16_t)~CD_HIRQ_SCDQ);
	MEMORY_WRITE(32, SCU(IST), ~IST_EXTERNAL_ALL);
	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), CD_HIRQ_SCDQ);

	for (uint32_t i = 0; i < SCU_MAC_INTERRUPTS; i++) {
		const uint32_t ist = _ist_external_wait();

		if (ist != 0) {
			_ist_samples++;
			_ist_named += ((ist & IST_EXTERNAL_00_NAMED) != 0) ? 1 : 0;
			_ist_other += ((ist & IST_EXTERNAL_ALL & ~IST_EXTERNAL_00_NAMED) != 0) ? 1 : 0;
		}

		MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ), (uint16_t)~CD_HIRQ_SCDQ);
		MEMORY_WRITE(32, SCU(IST), ~IST_EXTERNAL_ALL);
	}

	MEMORY_WRITE(16, CD_BLOCK(CD_HIRQ_MASK), 0);
}

// Sums until SCU_MAC_INTERRUPTS interrupts have come, and writes the line of the phase `name`.
static void
_phase_run(const char *name, void (*start)(void), void (*stop)(void), uint64_t expected)
{
	uint32_t runs = 0;
	uint32_t wrong = 0;

	_interrupts = 0;
	start();

	while (_interrupts < SCU_MAC_INTERRUPTS) {
		wrong += (_sum() != expected) ? 1 : 0;
		runs++;
	}

	stop();

	dbgio_printf("scu_mac %s runs %lu wrong %lu interrupts %lu\n", name, (unsigned long)runs, (unsigned long)wrong,
	    (unsigned long)_interrupts);
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	uint32_t term = TERM_SEED;

	for (uint32_t i = 0; i < SCU_MAC_TERMS; i++) {
		_a[i] = (int32_t)term;
		term = term * TERM_STEP + 1;
		_b[i] = (int32_t)term;
		term = term * TERM_STEP + 1;
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	// The reference, with nothing to interrupt it.
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	const uint64_t expected = _sum();
	cpu_intc_mask_set(sr_mask);

	_phase_run("timer0", _timer_start, _timer_stop, expected);
	_phase_run("external0", _external_start, _external_stop, expected);

	_ist_sample();

	dbgio_printf("scu_mac ist external00 samples %lu named %lu other %lu\n", (unsigned long)_ist_samples,
	    (unsigned long)_ist_named, (unsigned long)_ist_other);
	dbgio_flush();

	for (;;) {
	}
}
