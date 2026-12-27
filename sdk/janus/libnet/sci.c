/**
 *    Name:         sci.c
 *    Description:  The master SH-2's SCI as the link's line (#47): asynchronous, 8 bits, no parity, one stop bit, a buffer
 *                  each way that the SCI's interrupts fill and empty
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What the console's link cable (HSS-0107) wires is known from schematics and not from a console of ours:
 *    saturn-link's hw/pico-link/README.md has the sources. The rear port has both SH-2s' SCIs, and the cable crosses
 *    each one's TxD with the other console's RxD and joins the two SCKs. Both modes of the SCI are then possible.
 *
 *    - The asynchronous one is used here: it takes no clock from the other end, so neither has to be the first. Its most
 *      is a bit every 128 cycles, 209,954 bit/s with the clock of 320 pixels and 223,721 with that of 352 (13.2.8). Jo
 *      Engine's serial.c (2026.13, MIT) sets SMR and BRR to 0, that rate, for this cable, and its header says it was tried on
 *      US and Japanese consoles.
 *    //? The clocked mode is 8 times faster, with one end driving SCK: which of the two, and whether the cable carries
 *    //? 1.8 MHz through the console's 100 ohm and 100 pF, isn't known here.
 *    //? The slave's SCI, which the cable also joins, isn't used.
 *
 *    Where the pages and sections below are from: the SH7604 hardware manual.
 */

#include <stddef.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/perf.h>
#include <cpu/sci.h>

#include <cpu-internal.h>

#include "net-internal.h"

// SCR (13.2.6, pp. 339-341).
#define SCR_TIE			0x80
#define SCR_RIE			0x40	// RXI and ERI
#define SCR_TE			0x20
#define SCR_RE			0x10
// SSR (13.2.7, pp. 342-345).
#define SSR_TDRE		0x80
#define SSR_RDRF		0x40
#define SSR_ORER		0x20
#define SSR_FER			0x10
#define SSR_PER			0x08
#define SSR_TEND		0x04
#define SSR_ERRORS		(SSR_ORER | SSR_FER | SSR_PER)

#define MASK_ALL		15	// SR's I3-I0: nothing but the NMI and the user break
#define IPRB_SCI_SHIFT		12	// 5.3.2, p. 90

// A bit's cycles: 128 x 4^n x (N + 1) (13.2.8, p. 349).
#define BIT_CYCLES_MIN		128U
#define DIVISOR_MAX		256U
#define CLOCKS_COUNT		4U
#define CHARACTER_BITS		10	// start, 8 of data, stop

// Powers of two. At the default rate a frame of the display is 186 characters: what comes in five frames without a
// net_poll(), and three frames of what goes out.
#define RECEIVE_SIZE		1024
#define RECEIVE_MASK		(RECEIVE_SIZE - 1)
#define SEND_SIZE		512
#define SEND_MASK		(SEND_SIZE - 1)

// cpu_sci_tx.c's (#1076): the log's lines and stdout's text aren't sent between the two. Weak, so that this
// file links with a libjanus that doesn't have them: there the text lands among the frames, whose CRC throws them away.
extern void __cpu_sci_tx_take(void) __attribute__((weak));
extern void __cpu_sci_tx_give(void) __attribute__((weak));

static bool _open;
static uint32_t _rate;
static uint32_t _bit_cycles;
static net_sci_counts_t _counts;

static uint8_t _level_before;
static cpu_intc_ihr_t _eri_before;
static cpu_intc_ihr_t _rxi_before;

// The interrupt writes the head and the program the tail of what comes, and the other way round of what goes, so neither
// needs the interrupts masked.
static uint8_t _receive[RECEIVE_SIZE];
static volatile uint32_t _receive_head;
static volatile uint32_t _receive_tail;
static uint8_t _send[SEND_SIZE];
static volatile uint32_t _send_head;
static volatile uint32_t _send_tail;

static inline volatile cpu_ioregs_t * __always_inline
_ioregs(void)
{
	return (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
}

// The errors, RDR, then RDRF (figure 13.7, pp. 360-362). A flag is cleared by a 0 written after it was read at 1, and
// nothing more is received while an error's is up.
static void __interrupt_handler
_receive_handler(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();
	const uint8_t ssr = cpu_ioregs->ssr;

	if ((ssr & (SSR_RDRF | SSR_ERRORS)) != 0) {
		const uint8_t byte = cpu_ioregs->rdr;

		cpu_ioregs->ssr = cpu_ioregs->ssr & (uint8_t)~(ssr & (SSR_RDRF | SSR_ERRORS));

		if ((ssr & SSR_ERRORS) != 0) {
			if ((ssr & SSR_ORER) != 0) {
				_counts.overruns++;
			}
			if ((ssr & SSR_FER) != 0) {
				_counts.framings++;
			}
		}

		// After an overrun RDR has a good character, the one before the lost. The frame is lost with or without it.
		const uint32_t head = _receive_head;

		if ((head - _receive_tail) < RECEIVE_SIZE) {
			_receive[head & RECEIVE_MASK] = byte;
			_receive_head = head + 1;
		} else {
			_counts.full++;
		}
	}

	// "A read instruction for synchronization" between the source's clear and the RTE (5.7, note 3, p. 105).
	(void)cpu_ioregs->ssr;
}

// TIE is on exactly while there is something to send: TDRE stays at 1 and would ask for good.
static void __interrupt_handler
_send_handler(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();
	const uint32_t tail = _send_tail;

	if ((cpu_ioregs->ssr & SSR_TDRE) != 0) {
		if (tail != _send_head) {
			cpu_ioregs->tdr = _send[tail & SEND_MASK];
			cpu_ioregs->ssr = cpu_ioregs->ssr & (uint8_t)~SSR_TDRE;
			_send_tail = tail + 1;
		} else {
			cpu_ioregs->scr = cpu_ioregs->scr & (uint8_t)~SCR_TIE;
		}
	}

	(void)cpu_ioregs->ssr;
}

static uint32_t
_read(void *work __unused, uint8_t *bytes, uint32_t size)
{
	const uint32_t tail = _receive_tail;
	const uint32_t there = _receive_head - tail;
	const uint32_t count = (size < there) ? size : there;

	for (uint32_t i = 0; i < count; i++) {
		bytes[i] = _receive[(tail + i) & RECEIVE_MASK];
	}
	_receive_tail = tail + count;

	return count;
}

static uint32_t
_write(void *work __unused, const uint8_t *bytes, uint32_t size)
{
	if (!_open) {
		return 0;
	}

	const uint32_t head = _send_head;
	const uint32_t room = SEND_SIZE - (head - _send_tail);
	const uint32_t count = (size < room) ? size : room;

	if (count == 0) {
		return 0;
	}

	for (uint32_t i = 0; i < count; i++) {
		_send[(head + i) & SEND_MASK] = bytes[i];
	}
	__asm__ volatile ("" : : : "memory");
	_send_head = head + count;

	// The interrupt also writes SCR.
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_ioregs()->scr = _ioregs()->scr | SCR_TIE;
	cpu_intc_mask_set(mask);

	return count;
}

// SMR's n and BRR's N for the nearest rate that isn't over the one asked.
static bool
_divisor_get(uint32_t rate, uint8_t *n, uint8_t *brr)
{
	const uint32_t hz = __cpu_perf_clock_hz_get();

	for (uint32_t i = 0; i < CLOCKS_COUNT; i++) {
		const uint32_t unit = BIT_CYCLES_MIN << (2 * i);
		const uint32_t divisor = (hz + ((unit * rate) - 1)) / (unit * rate);

		if (divisor <= DIVISOR_MAX) {
			*n = (uint8_t)i;
			*brr = (uint8_t)(divisor - 1);
			_bit_cycles = unit * divisor;
			_rate = hz / _bit_cycles;
			return true;
		}
	}

	return false;
}

const net_serial_t *
net_sci_open(const net_sci_config_t *config)
{
	static const net_sci_config_t defaults = {0};
	static const net_serial_t serial = {.read = _read, .write = _write, .work = NULL};

	if (config == NULL) {
		config = &defaults;
	}

	const uint32_t rate = (config->rate == 0) ? NET_SCI_RATE_DEFAULT : config->rate;
	uint8_t n;
	uint8_t brr;

	if ((cpu_dual_executor_get() != CPU_MASTER) || (rate > (__cpu_perf_clock_hz_get() / BIT_CYCLES_MIN) + 1)) {
		return NULL;
	}

	net_sci_close();

	if (!_divisor_get(rate, &n, &brr)) {
		_rate = 0;
		return NULL;
	}

	_receive_head = 0;
	_receive_tail = 0;
	_send_head = 0;
	_send_tail = 0;
	(void)memset(&_counts, 0, sizeof(_counts));

	// What the log had still goes out, at its own rate.
	if (__cpu_sci_tx_take != NULL) {
		__cpu_sci_tx_take();
	} else {
		__cpu_sci_tx_flush();
	}

	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	_level_before = (uint8_t)(cpu_ioregs->iprb >> IPRB_SCI_SHIFT);
	_eri_before = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_SCI_ERI);
	_rxi_before = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_SCI_RXI);

	__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_ERI, _receive_handler);
	__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_RXI, _receive_handler);
	__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_TXI, _send_handler);
	cpu_sci_interrupt_priority_set(((config->priority == 0) || (config->priority > MASK_ALL))
	    ? NET_SCI_PRIORITY_DEFAULT : config->priority);

	// 13.3.2 (figure 13.4, p. 356): both ways off, the format, the rate, one bit's time and then both on.
	cpu_ioregs->scr = 0;
	cpu_ioregs->smr = n;
	cpu_ioregs->brr = brr;
	// A pass takes more than a cycle.
	for (volatile uint32_t i = _bit_cycles; i > 0; i--) {
	}
	cpu_ioregs->ssr = cpu_ioregs->ssr & (uint8_t)~(SSR_RDRF | SSR_ERRORS);
	cpu_ioregs->scr = SCR_TE | SCR_RE | SCR_RIE;

	_open = true;
	cpu_intc_mask_set(mask);

	return &serial;
}

void
net_sci_close(void)
{
	if (!_open || (cpu_dual_executor_get() != CPU_MASTER)) {
		return;
	}

	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_open = false;

	// TE's clear cuts the character on the pin: two are left at most, TSR's and TDR's.
	cpu_ioregs->scr = cpu_ioregs->scr & (uint8_t)~SCR_TIE;
	for (uint32_t i = 2 * CHARACTER_BITS * _bit_cycles; ((cpu_ioregs->ssr & SSR_TEND) == 0) && (i > 0); i--) {
	}
	cpu_ioregs->scr = 0;

	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_ERI, _eri_before);
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_RXI, _rxi_before);
	__cpu_sci_txi_claim();
	cpu_sci_interrupt_priority_set(_level_before);
	cpu_intc_mask_set(mask);

	__cpu_sci_stdio_init();
	if (__cpu_sci_tx_give != NULL) {
		__cpu_sci_tx_give();
	}
}

uint32_t
net_sci_rate_get(void)
{
	return _open ? _rate : 0;
}

void
net_sci_counts_get(net_sci_counts_t *counts)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	*counts = _counts;
	cpu_intc_mask_set(mask);
}
