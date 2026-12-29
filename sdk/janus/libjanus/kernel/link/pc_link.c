/**
 *    Name:         pc_link.c
 *    Description:  The PC link on the master's SCI (#1076): the registers, the interrupts and the program's turn. The
 *                  protocol is pc_link_core.c's, and the run of a program kernel/sys/program_run.c's
 *    Version:      0.4.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.3.0: reception by the DMAC, #1081), 28-12-2026 (0.2.0: the hold of 45H, #1090; 0.2.1:
 *                  the run is program_run.c's, #1138), 29-12-2026 (0.4.0: by interrupt no faster than N + 1 = 3, #1215)
 *    Author:       Sebastian Toyos
 *
 *    The core has one writer at a time: the SCI's interrupts, which are all at one level, and the program's loop with
 *    every interrupt masked. The interrupts are the server's own handlers and not cpu/sci.h's callbacks: cpu_sci.c
 *    clears a flag after the callback, which by then may be the next character's.
 *
 *    By DMA (#1081) the DMAC takes each character into the program's ring and no interrupt of the SCI is accepted, so
 *    the program's loop is the core's only writer: it takes the ring's bytes, and sends the answers by polling.
 *
 *    Where the pages and sections below are from: the SH7604 hardware manual.
 */

#include <stddef.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/perf.h>
#include <cpu/sci.h>

#include <scu/dma.h>
#include <scu/map.h>

#include <sys/init.h>
#include <sys/log.h>

#include <vdp.h>

#include <cpu-internal.h>
#include <mm/lwram-internal.h>

#include "sys/program-internal.h"

#include "pc_link-internal.h"

// SCR (13.2.6, pp. 339-341).
#define SCR_TIE			0x80	// TXI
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

// CHCR (9.2.4, pp. 237-241): the destination goes up (DM 01), the source stays, a byte each, module request, the edge
// detection that 9.2.6 asks for (DS 1, DL 0), cycle-steal. Table 9.9's setting (p. 284) without its interrupt.
#define CHCR_DE			0x00000001
#define CHCR_TE			0x00000002
#define CHCR_RING		(0x00004000 | 0x00000040 | CHCR_DE)
// DMAOR (9.2.7, pp. 243-244): DME, with NMIF and AE, which stop both channels.
#define DMAOR_DME		0x00000001
#define DMAOR_STOPPED		0x00000006
// The reads of SSR in which the DMAC takes a character that stands as the channel is enabled, and more.
#define RING_TAKE_READS		16

// What came of asking for the next character.
typedef enum take {
	TAKE_NONE,
	TAKE_BYTE,
	TAKE_LOST
} take_t;

#define BITS_PER_CHARACTER	10	// start, 8 of data, stop
// The shortest character the server takes by interrupt, in the CPU's cycles (#1215). V-blank-in's handler runs at level
// 15, the highest the SCI can have, so it isn't preempted: on chevoz f3ef7547 it took up to 2,896 cycles in a program
// that draws nothing and 3,502 in samples/pc_link, by where the code fell. A character waits in one register, so the
// SCI's interrupt has to be accepted and read RDR (about 200 cycles more) before the next one is whole: at N + 1 = 2,
// 2,560 cycles, characters were lost. N + 1 = 3, 3,840 cycles, is the first with room.
//?	The console's cycles for those handlers aren't measured (#92), and a program's own V-blank-in handler adds to them.
#define INTERRUPT_CHARACTER_MIN	3840
// A bit's cycles: 128 x 4^n x (N + 1) (13.2.8, p. 349).
#define BIT_CYCLES(n, brr)	((128UL << (2 * (n))) * ((brr) + 1UL))

#define PARTITION_MASK		0xE0000000UL

#define HWRAM_START		HWRAM(0)
#define HWRAM_END		HWRAM(HWRAM_SIZE)
#define LWRAM_START		LWRAM(0)
#define LWRAM_END		LWRAM(LWRAM_SIZE)
#define PROGRAM_START		HWRAM(0x4000)	// ldscripts/janus.x

#define KEPT_LWRAM_HEAP		0	// core.kept's entry that can change with the server open

#define CHANGED_BITS		32
#define CHANGED_COUNT		((PC_LINK_ASSETS_MAX + CHANGED_BITS - 1) / CHANGED_BITS)

static pc_link_core_t _core;
static pc_link_divisor_t _divisor;
static pc_link_receive_t _receive;
static bool _open;
static void (*_replaced)(uint32_t address);

// The level and the handlers the SCI had.
static uint8_t _level_before;
static cpu_intc_ihr_t _eri_before;
static cpu_intc_ihr_t _rxi_before;

static const pc_link_text_t _text = { __cpu_sci_tx_taken_start, __cpu_sci_tx_taken_byte };

// By DMA: the ring past the cache, its bytes, how many of this arming are taken and how many are known to have come.
static const volatile uint8_t *_ring;
static uint32_t _ring_size;
static uint32_t _ring_taken;
static uint32_t _ring_seen;
// Someone else has set the channel since: it isn't the server's to touch.
static bool _ring_stolen;

// Since when no character has come: the count of them, and cpu_perf's.
static uint32_t _quiet_received;
static uint32_t _quiet_start;

static const pc_link_asset_t * const *_assets;
static uint32_t _assets_count;
static uint32_t _changed[CHANGED_COUNT];

extern uint8_t __lwram_end[] __weak;

static inline volatile cpu_ioregs_t * __always_inline
_ioregs(void)
{
	return (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
}

static uint32_t
_address_of(const void *pointer)
{
	return ((uint32_t)pointer & ~PARTITION_MASK);
}

// A flag is cleared by a 0 written after it was read at 1; a 1 written leaves it (13.2.7, p. 342). So one that comes up
// between the read and the write stays up.
static inline void __always_inline
_ssr_clear(uint8_t flags)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();

	cpu_ioregs->ssr = cpu_ioregs->ssr & (uint8_t)~flags;
}

// The transmitter's interrupt is on exactly while there is something to send: TDRE stays at 1 and would ask for good.
static inline void __always_inline
_tie_update(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();

	if (_receive != PC_LINK_RECEIVE_INTERRUPT) {
		return;
	}

	const uint8_t scr = cpu_ioregs->scr;

	if (_core.state == PC_LINK_STATE_SEND) {
		if ((scr & SCR_TIE) == 0) {
			cpu_ioregs->scr = scr | SCR_TIE;
		}
	} else if ((scr & SCR_TIE) != 0) {
		cpu_ioregs->scr = scr & (uint8_t)~SCR_TIE;
	}
}

// The channel's registers, by name: a pointer to them would be one into a packed struct.
#define RING_CHANNEL		(_ioregs()->channels[PC_LINK_DMAC_CHANNEL])

// The bytes of this arming that are in memory: TCR counts down as each one has been written (9.3.1, p. 245).
static uint32_t
_ring_arrived(void)
{
	return ((RING_CHANNEL.chcrn & CHCR_TE) != 0) ? _ring_size : (_ring_size - RING_CHANNEL.tcrn);
}

// The channel off, with what it was writing written: CHCR is read back (7.11.2, pp. 210-211).
static void
_ring_stop(void)
{
	RING_CHANNEL.chcrn = CHCR_RING & ~CHCR_DE;
	(void)RING_CHANNEL.chcrn;
}

// The channel from the ring's position at, which is short of its end, with DE at 0 when its registers are changed
// (9.5, note 2, p. 285). A character that came while it was off is in RDR, and the CPU takes it.
//
//? Table 9.6 calls the request "edge", and the manual doesn't say whether one raised before DE is kept. So one that
//? still stands after the channel is enabled is taken by the CPU too.
static void
_ring_start(uint32_t at)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();

	while (true) {
		// Not into the last byte: a count of 0 is 16,777,216 (9.2.3, p. 236).
		if (((cpu_ioregs->ssr & SSR_RDRF) != 0) && (at < (_ring_size - 1))) {
			*(volatile uint8_t *)&_ring[at] = cpu_ioregs->rdr;
			_ssr_clear(SSR_RDRF);
			at++;
		}

		RING_CHANNEL.darn = (uint32_t)(uintptr_t)_ring + at;
		RING_CHANNEL.tcrn = _ring_size - at;
		// TE, which was read at 1 if it is up, goes with this (9.2.4, p. 240).
		(void)RING_CHANNEL.chcrn;
		RING_CHANNEL.chcrn = CHCR_RING;

		uint32_t reads = RING_TAKE_READS;

		while (((cpu_ioregs->ssr & SSR_RDRF) != 0) && (reads > 0)) {
			reads--;
		}

		if ((reads > 0) || (RING_CHANNEL.tcrn != (_ring_size - at)) || (at >= (_ring_size - 1))) {
			break;
		}

		_ring_stop();
	}
}

// The ring from its start again, with all of it taken. The DMAC has no mode that goes round by itself, so this is what
// goes round.
static void
_ring_arm(void)
{
	_ring_stop();
	_ring_taken = 0;
	_ring_seen = 0;
	_ring_start(0);
}

// The next character by DMA. A character was lost when ORER, FER or PER are up, and then nothing more is stored (13.4,
// p. 375), so what the ring has came before it and is given first. A ring that is full is not a loss by itself: the
// channel stops at its count, the next character waits in RDR, and only a second one raises ORER.
static take_t
_ring_take(uint8_t *byte)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();

	if (_ring_taken == _ring_seen) {
		if (_ring_stolen) {
			return TAKE_NONE;
		}

		// Whoever else starts a transfer on the channel sets DRCR, its source or its mode.
		if ((cpu_ioregs->drcrn[PC_LINK_DMAC_CHANNEL] != CPU_DMAC_RESOURCE_SELECT_RXI) ||
		    (RING_CHANNEL.sarn != (uint32_t)(uintptr_t)&cpu_ioregs->rdr) ||
		    ((RING_CHANNEL.chcrn & ~(CHCR_TE | CHCR_DE)) != (CHCR_RING & ~CHCR_DE))) {
			_ring_stolen = true;
			return TAKE_NONE;
		}

		// The reset button's NMI stops the DMAC, and so does an address error or cpu_dmac_disable().
		if ((cpu_ioregs->dmaor & (DMAOR_STOPPED | DMAOR_DME)) != DMAOR_DME) {
			cpu_dmac_enable();
		}

		const uint8_t ssr = cpu_ioregs->ssr;

		_ring_seen = _ring_arrived();

		if (_ring_taken == _ring_seen) {
			const uint8_t errors = ssr & SSR_ERRORS;

			if (errors != 0) {
				_core.counts.overruns += ((errors & SSR_ORER) != 0) ? 1 : 0;
				_core.counts.framings += ((errors & SSR_FER) != 0) ? 1 : 0;
				// With RDRF, or the arming takes for good the character before the lost one.
				_ring_stop();
				_ssr_clear(cpu_ioregs->ssr & (SSR_ERRORS | SSR_RDRF));
				_ring_arm();

				return TAKE_LOST;
			}

			if (_ring_taken >= (_ring_size / 2)) {
				const uint8_t mask = cpu_intc_mask_get();

				cpu_intc_mask_set(MASK_ALL);
				_ring_stop();

				// One may have come since it was looked at: the channel goes on where it was, and the next call takes it.
				const uint32_t arrived = _ring_arrived();

				if (arrived == _ring_taken) {
					_ring_arm();
				} else if (arrived < _ring_size) {
					_ring_start(arrived);
				}

				cpu_intc_mask_set(mask);
			}

			return TAKE_NONE;
		}
	}

	*byte = _ring[_ring_taken];
	_ring_taken++;

	return TAKE_BYTE;
}

// Figure 13.7's order (pp. 360-362): the errors, RDR, and RDRF's clear. While an error flag is up nothing more is
// received (p. 361, note), so it is cleared here too. After an overrun RDR has the character before the lost one, and
// after a framing error one that isn't right: neither is worth keeping, as the command is lost.
static void
_character_take(uint8_t ssr)
{
	const uint8_t errors = ssr & SSR_ERRORS;
	const uint8_t byte = _ioregs()->rdr;

	_ssr_clear(errors | (ssr & SSR_RDRF));

	if (errors == 0) {
		__pc_link_core_receive(&_core, byte);
		return;
	}

	if ((errors & SSR_ORER) != 0) {
		_core.counts.overruns++;
	}
	if ((errors & SSR_FER) != 0) {
		_core.counts.framings++;
	}

	__pc_link_core_lost(&_core);
}

// With TDRE at 1. The character into TDR, then TDRE's clear (figure 13.5, p. 358).
static void
_character_put(void)
{
	uint8_t byte;

	if (__pc_link_core_send(&_core, &byte)) {
		_ioregs()->tdr = byte;
		_ssr_clear(SSR_TDRE);
	}
}

static inline void __always_inline
_received(void)
{
	const uint8_t ssr = _ioregs()->ssr;

	if ((ssr & (SSR_RDRF | SSR_ERRORS)) != 0) {
		_character_take(ssr);
		_tie_update();
	}

	// "A read instruction for synchronization" between the source's clear and the RTE (5.7, note 3, p. 105).
	(void)_ioregs()->ssr;
}

static void __interrupt_handler
_receive_handler(void)
{
	_received();
}

static void __interrupt_handler
_send_handler(void)
{
	if ((_ioregs()->ssr & SSR_TDRE) != 0) {
		_character_put();
		_tie_update();
	}

	(void)_ioregs()->ssr;
}

// Janus's heap and stacks, and what a program places in low work RAM. High work RAM is the running program's whole, its
// heap and what it reserves past it (sys_start.heap_end): _core.own.
static void
_kept_add(uint32_t start, uint32_t end)
{
	// In low work RAM only: in high work RAM it is own's, or below the program, where nothing is written.
	if ((end <= start) || (end <= LWRAM_START) || (end > LWRAM_END)) {
		return;
	}

	_core.kept[_core.kept_count].start = (start < LWRAM_START) ? LWRAM_START : start;
	_core.kept[_core.kept_count].end = end;
	_core.kept_count++;
}

// Made at its first allocation, so it may come with the server already open.
static void
_kept_heap_update(void)
{
	uint32_t start = 0;
	uint32_t end = 0;

	if (__lwram_heap_range_get != NULL) {
		__lwram_heap_range_get(&start, &end);
	}

	_core.kept[KEPT_LWRAM_HEAP].start = start;
	_core.kept[KEPT_LWRAM_HEAP].end = end;
}

static void
_kept_set(const pc_link_area_t *log, const pc_link_area_t *ring)
{
	_kept_heap_update();
	_core.kept_count = KEPT_LWRAM_HEAP + 1;

	_kept_add(LWRAM_START, _address_of(__lwram_end));
	_kept_add(_address_of(cpu_dual_master_stack_end_get()), _address_of(cpu_dual_master_stack_get()));
	_kept_add(_address_of(cpu_dual_slave_stack_end_get()), _address_of(cpu_dual_slave_stack_get()));

	if (sys_start.stack != NULL) {
		// With no end known, all that is under it.
		_kept_add((sys_start.stack_end != NULL) ? _address_of(*sys_start.stack_end) : LWRAM_START,
		    _address_of(*sys_start.stack));
	}

	_kept_add(_address_of(log->address), _address_of(log->address) + log->size);
	_kept_add(_address_of(ring->address), _address_of(ring->address) + ring->size);

	// Past high work RAM's program start too: an EXECUTE may not land on what it is staged in.
	if (_core.staging_size != 0) {
		_core.kept[_core.kept_count].start = _core.staging;
		_core.kept[_core.kept_count].end = _core.staging + _core.staging_size + PC_LINK_STAGING_RUN_SIZE;
		_core.kept_count++;
	}
}

static bool
_in_work_ram(const pc_link_area_t *area)
{
	const uint32_t start = _address_of(area->address);
	const bool high = (start >= PROGRAM_START) && (start < HWRAM_END) && (area->size <= (HWRAM_END - start));
	const bool low = (start >= LWRAM_START) && (start < LWRAM_END) && (area->size <= (LWRAM_END - start));

	return (high || low);
}

static bool
_staging_set(const pc_link_area_t *staging)
{
	_core.staging = 0;
	_core.staging_size = 0;

	if (staging->size == 0) {
		return true;
	}

	const uint32_t start = _address_of(staging->address);

	if (((start & 3) != 0) || !_in_work_ram(staging) || (staging->size <= PC_LINK_STAGING_RUN_SIZE)) {
		return false;
	}

	_core.staging = start;
	// The run's code goes at its end, on 4 bytes.
	_core.staging_size = (staging->size - PC_LINK_STAGING_RUN_SIZE) & ~3UL;

	return true;
}

static void
_quiet_restart(void)
{
	_quiet_received = _core.received;
	_quiet_start = cpu_perf_count_get();
}

static uint32_t
_quiet_ticks(void)
{
	// The slowest of the FRT's divisors is 128 (cpu/frt.h): 2 seconds are at most 2^25 ticks.
	return ((__cpu_perf_clock_hz_get() >> (3 + (2 * (_ioregs()->tcr & 3)))) / 1000) * PC_LINK_QUIET_MS;
}

// 13.3.2 (figure 13.4, p. 356): TE and RE off, the format, the rate, one bit time and then both on.
static void
_sci_start(uint8_t scr)
{
	volatile cpu_ioregs_t * const cpu_ioregs = _ioregs();

	cpu_ioregs->scr = 0;
	// Asynchronous, 8 bits, no parity, one stop bit (13.2.5, pp. 336-338): what libssusb's serial driver opens.
	cpu_ioregs->smr = _divisor.n;
	cpu_ioregs->brr = _divisor.brr;

	// A pass takes more than a cycle.
	for (volatile uint32_t i = BIT_CYCLES(_divisor.n, _divisor.brr); i > 0; i--) {
	}

	_ssr_clear(SSR_RDRF | SSR_ERRORS);
	cpu_ioregs->scr = scr;
}

pc_link_result_t
pc_link_open(const pc_link_config_t *config)
{
	static const pc_link_config_t defaults;

	if (cpu_dual_executor_get() != CPU_MASTER) {
		return PC_LINK_ERROR_CPU;
	}

	if (config == NULL) {
		config = &defaults;
	}

	pc_link_close();

	if (!__pc_link_divisor_get(__cpu_perf_clock_hz_get(), (config->rate == 0) ? PC_LINK_RATE_DEFAULT : config->rate,
	    &_divisor)) {
		return PC_LINK_ERROR_RATE;
	}

	if ((config->receive == PC_LINK_RECEIVE_INTERRUPT) &&
	    ((BITS_PER_CHARACTER * BIT_CYCLES(_divisor.n, _divisor.brr)) < INTERRUPT_CHARACTER_MIN)) {
		log_error("pc_link: by interrupt %lu bit/s is too fast, take polling or DMA", _divisor.rate);
		return PC_LINK_ERROR_RATE;
	}

	if (!_staging_set(&config->staging)) {
		return PC_LINK_ERROR_STAGING;
	}

	if ((config->log.size != 0) && !_in_work_ram(&config->log)) {
		return PC_LINK_ERROR_LOG;
	}

	static const pc_link_area_t none;
	const bool dma = (config->receive == PC_LINK_RECEIVE_DMA);

	if (dma) {
		if ((config->ring.size < PC_LINK_RING_SIZE_MIN) || (config->ring.size > PC_LINK_RING_SIZE_MAX) ||
		    !_in_work_ram(&config->ring)) {
			log_error("pc_link: by DMA it needs a ring in work RAM, of %u bytes or more", PC_LINK_RING_SIZE_MIN);
			return PC_LINK_ERROR_RING;
		}

		// DE at 1 and TE at 0: a transfer under way, or one that waits for its request (9.2.4, pp. 236-240).
		if ((RING_CHANNEL.chcrn & (CHCR_TE | CHCR_DE)) == CHCR_DE) {
			log_error("pc_link: DMAC channel %u is taken, so nothing is received by DMA", PC_LINK_DMAC_CHANNEL);
			return PC_LINK_ERROR_DMAC;
		}
	}

	_core.own.start = PROGRAM_START;
	_core.own.end = HWRAM_END;
	_core.areas = config->areas;
	_core.areas_count = (config->areas == NULL) ? 0 : config->areas_count;
	_core.assets = _assets;
	_core.assets_count = _assets_count;
	_core.text = &_text;
	// Janus's copy of the VDP2's registers, which can't be read back: a PC that composes the picture reads it (#1090).
	_core.registers = _address_of(vdp2_regs_get());
	_kept_set(&config->log, dma ? &config->ring : &none);
	__pc_link_core_init(&_core);

	_receive = config->receive;
	_replaced = config->replaced;

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	_quiet_restart();

	// The log's last lines at their rate, and the next ones when the PC asks for them.
	__cpu_sci_tx_take((char *)config->log.address, config->log.size);

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	uint8_t scr = SCR_TE | SCR_RE;

	_level_before = (uint8_t)(_ioregs()->iprb >> 12);	// bits 15-12 (5.3.2, p. 90)

	if (_receive == PC_LINK_RECEIVE_DMA) {
		// RIE is what makes the request, and it goes to the CPU as well: at level 0 the CPU never accepts it
		// (9.3.2, p. 249). So no handler of the SCI runs, and nothing a program masks delays a character.
		scr |= SCR_RIE;
		cpu_sci_interrupt_priority_set(0);

		_ring = (const volatile uint8_t *)(CPU_CACHE_THROUGH | _address_of(config->ring.address));
		_ring_size = config->ring.size;
		_ring_stolen = false;
		_ring_stop();
		RING_CHANNEL.sarn = (uint32_t)(uintptr_t)&_ioregs()->rdr;
		_ioregs()->drcrn[PC_LINK_DMAC_CHANNEL] = CPU_DMAC_RESOURCE_SELECT_RXI;
	} else if (_receive == PC_LINK_RECEIVE_INTERRUPT) {
		scr |= SCR_RIE;

		_eri_before = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_SCI_ERI);
		_rxi_before = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_SCI_RXI);

		__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_ERI, _receive_handler);
		__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_RXI, _receive_handler);
		__cpu_intc_master_claim(CPU_INTC_INTERRUPT_SCI_TXI, _send_handler);
		cpu_sci_interrupt_priority_set(((config->priority == 0) || (config->priority > MASK_ALL))
		    ? PC_LINK_PRIORITY_DEFAULT : config->priority);
	}

	_sci_start(scr);
	_open = true;

	if (_receive == PC_LINK_RECEIVE_DMA) {
		_ring_arm();
		cpu_dmac_enable();
	}

	cpu_intc_mask_set(mask);

	return PC_LINK_OK;
}

// The last character has left the pin: a transmission still going would be cut by TE's clear. Two characters at most, the
// one in TSR and the one in TDR; a pass takes more than a cycle.
static void
_sent_wait(void)
{
	uint32_t passes = 2 * BITS_PER_CHARACTER * BIT_CYCLES(_divisor.n, _divisor.brr);

	while (((_ioregs()->ssr & SSR_TEND) == 0) && (passes > 0)) {
		passes--;
	}
}

void
pc_link_close(void)
{
	if (!_open || (cpu_dual_executor_get() != CPU_MASTER)) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	if (_core.guest != NULL) {
		_core.guest->closed();
		_core.guest = NULL;
	}

	_open = false;
	_sent_wait();

	if ((_receive == PC_LINK_RECEIVE_DMA) && !_ring_stolen) {
		_ring_stop();
		_ioregs()->drcrn[PC_LINK_DMAC_CHANNEL] = CPU_DMAC_RESOURCE_SELECT_DREQ;
	}

	_ioregs()->scr = 0;

	if (_receive == PC_LINK_RECEIVE_INTERRUPT) {
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_ERI, _eri_before);
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_RXI, _rxi_before);
		// TXI's handler is claimed again by the log's next line (cpu_sci_tx.c).
		__cpu_sci_txi_claim();
	}

	if (_receive != PC_LINK_RECEIVE_POLL) {
		cpu_sci_interrupt_priority_set(_level_before);
	}

	cpu_intc_mask_set(mask);

	// At their own rate, with the transmitter alone.
	__cpu_sci_stdio_init();
	__cpu_sci_tx_give();
}

// stopped: the program is, by gdb. What is queued then waits for a V blank that doesn't come.
static bool
_dma_idle(bool stopped)
{
	if ((scu_dma_level0_busy() != 0) || (scu_dma_level1_busy() != 0) || (scu_dma_level2_busy() != 0) ||
	    (!stopped && (vdp_dma_count_get() != 0))) {
		return false;
	}

	// CHCR's DE at 1 and TE at 0: the channel is transferring, or waits for a request (9.2.4, pp. 236-240). The
	// server's own waits for one for as long as it is open.
	for (uint32_t i = 0; i < CPU_DMAC_CHANNEL_COUNT; i++) {
		if (((_receive != PC_LINK_RECEIVE_DMA) || (i != PC_LINK_DMAC_CHANNEL)) &&
		    ((_ioregs()->channels[i].chcrn & (CHCR_TE | CHCR_DE)) == CHCR_DE)) {
			return false;
		}
	}

	return true;
}

// Whether the command could be finished now.
static bool
_command_finish(bool stopped)
{
	switch (_core.command) {
	case PC_LINK_COMMAND_UPLOAD:
		// The bytes went past the cache, which may hold what was there.
		if (_core.size != 0) {
			cpu_cache_area_purge((void *)_core.address, _core.size);
		}
		break;
	case PC_LINK_COMMAND_ASSET:
		if (!_dma_idle(stopped)) {
			return false;
		}
		__pc_link_core_asset_put(&_core);
		_changed[_core.address / CHANGED_BITS] |= 1UL << (_core.address % CHANGED_BITS);
		break;
	default:
		break;
	}

	return true;
}

static void __noreturn
_replace(void)
{
	if (_replaced != NULL) {
		_replaced(_core.entry);
	}

	cpu_intc_mask_set(MASK_ALL);
	_sent_wait();

	// Before anything is copied, which may land on the ring.
	if ((_receive == PC_LINK_RECEIVE_DMA) && !_ring_stolen) {
		_ring_stop();
	}

	_ioregs()->scr = 0;

	// With nothing staged the new program is in its place already, and nothing lands on this one's memory.
	static uint32_t room[PROGRAM_ROOM_SIZE / sizeof(uint32_t)];
	const bool staged = (_core.staged_size != 0);
	const program_run_t run = {
		.moves = {
			// An odd size copies one byte more, over the program that ends here.
			{ .to = _core.staged_address, .from = _core.staged_from, .size = (_core.staged_size + 1) & ~1UL }
		},
		.entry = _core.entry,
		.room = staged ? (void *)(uintptr_t)(_core.staging + _core.staging_size) : (void *)room
	};

	__program_run(&run);
}

// Everything the SCI has, until the command that is on the line is done: with nothing else to receive it, the program's
// loop can't go on in the middle of one. No interrupt gets in either: Janus's own V-blank ones can take over 95 us, more
// than a character at 104977 bit/s, and lost some there (chevoz, 27-12-2026).
//
// So the FRT's wraps aren't counted, and the time is FRC's own steps: a pass is far shorter than a turn of it (19.5 ms).
static void
_line_serve_sci(void)
{
	const uint32_t quiet = _quiet_ticks();
	uint32_t elapsed = 0;

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	uint16_t last = cpu_frt_count_get();

	do {
		const uint8_t ssr = _ioregs()->ssr;

		if ((ssr & (SSR_RDRF | SSR_ERRORS)) != 0) {
			_character_take(ssr);
			elapsed = 0;
		} else if (((ssr & SSR_TDRE) != 0) && (_core.state == PC_LINK_STATE_SEND)) {
			_character_put();
		} else {
			const uint16_t now = cpu_frt_count_get();

			elapsed += (uint16_t)(now - last);
			last = now;

			if (elapsed >= quiet) {
				__pc_link_core_quiet(&_core);
				elapsed = 0;
			}
		}
	} while (__pc_link_core_waiting(&_core) || (_core.state == PC_LINK_STATE_SEND));

	_quiet_restart();

	cpu_intc_mask_set(mask);
}

// The whole answer, by polling and with the interrupts as the program has them: no TXI is accepted by DMA, and the PC
// sends nothing while it reads.
static void
_answer_send(void)
{
	while (_core.state == PC_LINK_STATE_SEND) {
		if ((_ioregs()->ssr & SSR_TDRE) != 0) {
			_character_put();
		}
	}
}

// What the ring has: given to the core, until a byte asks gdb's stub to stop the program. The stub reads what follows.
static void
_ring_serve(void)
{
	while (true) {
		uint8_t byte;

		const take_t take = _ring_take(&byte);

		if (take == TAKE_NONE) {
			break;
		}

		if (take == TAKE_LOST) {
			__pc_link_core_lost(&_core);
			continue;
		}

		__pc_link_core_receive(&_core, byte);

		if ((_core.state == PC_LINK_STATE_IDLE) && (_core.guest != NULL) && _core.guest->stopping()) {
			break;
		}
	}

	_answer_send();
}

// _line_serve_sci()'s, from the ring: for a program stopped by gdb, with a command on the line.
static void
_line_serve_ring(void)
{
	const uint32_t quiet = _quiet_ticks();
	uint32_t elapsed = 0;

	uint16_t last = cpu_frt_count_get();

	do {
		uint8_t byte;

		const take_t take = _ring_take(&byte);

		if (take == TAKE_BYTE) {
			__pc_link_core_receive(&_core, byte);
			elapsed = 0;
		} else if (take == TAKE_LOST) {
			__pc_link_core_lost(&_core);
		} else {
			const uint16_t now = cpu_frt_count_get();

			elapsed += (uint16_t)(now - last);
			last = now;

			if (elapsed >= quiet) {
				__pc_link_core_quiet(&_core);
				elapsed = 0;
			}
		}

		_answer_send();
	} while (__pc_link_core_waiting(&_core));

	_quiet_restart();
}

static void
_line_serve(void)
{
	if (_receive == PC_LINK_RECEIVE_DMA) {
		_line_serve_ring();
	} else {
		_line_serve_sci();
	}
}

// pc_link_poll()'s turn.
static void
_poll_once(void)
{
	// The program may have taken the FRT's overflow since: the time goes on from here.
	if (!cpu_perf_counting()) {
		cpu_perf_init();
		_quiet_restart();
	}

	if (_receive != PC_LINK_RECEIVE_INTERRUPT) {
		if (_receive == PC_LINK_RECEIVE_DMA) {
			_ring_serve();
		} else {
			_line_serve();
		}

		if (_core.guest != NULL) {
			_core.guest->polled();
		}
	}

	if ((_receive == PC_LINK_RECEIVE_DMA) && _ring_stolen) {
		pc_link_close();
		log_error("pc_link: DMAC channel %u was set by another: the server is closed", PC_LINK_DMAC_CHANNEL);
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	_kept_heap_update();

	if (_core.received != _quiet_received) {
		_quiet_restart();
	} else if (__pc_link_core_waiting(&_core) && ((cpu_perf_count_get() - _quiet_start) >= _quiet_ticks())) {
		__pc_link_core_quiet(&_core);
		_tie_update();
	}

	const pc_link_state_t state = _core.state;

	cpu_intc_mask_set(mask);

	// In these two states the interrupts change nothing of the core but the count of what comes, so they are the loop's.
	if (state == PC_LINK_STATE_RUN) {
		_replace();
	}

	if ((state == PC_LINK_STATE_DONE) && _command_finish(false)) {
		cpu_intc_mask_set(MASK_ALL);
		__pc_link_core_answer(&_core, PC_LINK_STATUS_OK);
		_tie_update();
		cpu_intc_mask_set(mask);

		if (_receive == PC_LINK_RECEIVE_POLL) {
			_line_serve();
		} else if (_receive == PC_LINK_RECEIVE_DMA) {
			_answer_send();
		}
	}
}

// PICTURE's hold (#1090): the program stands here, between two of its frames, while a PC reads its picture, so that nothing
// of its loop changes VRAM, color RAM or the registers meanwhile. Its interrupts, the slave and the DMAs go on. It ends
// when the PC says so, or when nothing comes for PC_LINK_HOLD_MS.
static void
_hold_serve(void)
{
	const uint32_t limit = (_quiet_ticks() / PC_LINK_QUIET_MS) * PC_LINK_HOLD_MS;

	uint32_t received = _core.received;
	uint32_t start = cpu_perf_count_get();

	_core.held = true;

	while (_open && _core.hold) {
		_poll_once();

		if (received != _core.received) {
			received = _core.received;
			start = cpu_perf_count_get();
		} else if ((cpu_perf_count_get() - start) >= limit) {
			_core.hold = false;
		}
	}

	_core.held = false;
}

void
pc_link_poll(void)
{
	if (!_open || (cpu_dual_executor_get() != CPU_MASTER)) {
		return;
	}

	_poll_once();

	if (_core.hold) {
		_hold_serve();
	}
}

void
__pc_link_receive(void)
{
	_received();
}

bool
__pc_link_keep(uint32_t start, uint32_t size)
{
	const pc_link_range_t range = { start, start + size };

	_kept_heap_update();

	for (uint32_t i = 0; i < _core.kept_count; i++) {
		if ((range.start < _core.kept[i].end) && (_core.kept[i].start < range.end)) {
			return false;
		}
	}

	if (_core.kept_count == PC_LINK_KEPT_MAX) {
		return false;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_core.kept[_core.kept_count] = range;
	_core.kept_count++;
	cpu_intc_mask_set(mask);

	return true;
}

void
__pc_link_guest_set(const pc_link_guest_t *guest)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	_core.guest = guest;

	if (_receive == PC_LINK_RECEIVE_INTERRUPT) {
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_ERI, guest->receive_entry);
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SCI_RXI, guest->receive_entry);
	}

	cpu_intc_mask_set(mask);
}

// With the program stopped, and every interrupt masked: a command that was on the line when it stopped, or that has just
// started, to its end.
static void
_line_finish(void)
{
	while (_core.state != PC_LINK_STATE_IDLE) {
		_line_serve();

		if (_core.state == PC_LINK_STATE_RUN) {
			_replace();
		}

		if ((_core.state == PC_LINK_STATE_DONE) && _command_finish(true)) {
			__pc_link_core_answer(&_core, PC_LINK_STATUS_OK);
		}
	}

	_tie_update();
}

uint8_t
__pc_link_line_take(void)
{
	_line_finish();

	while (true) {
		if (_receive == PC_LINK_RECEIVE_DMA) {
			uint8_t byte;

			const take_t take = _ring_take(&byte);

			if (take == TAKE_NONE) {
				continue;
			}

			return (take == TAKE_BYTE) ? byte : 0;
		}

		const uint8_t ssr = _ioregs()->ssr;

		if ((ssr & SSR_ERRORS) != 0) {
			_ssr_clear(ssr & (SSR_ERRORS | SSR_RDRF));
			_core.counts.overruns += ((ssr & SSR_ORER) != 0) ? 1 : 0;
			_core.counts.framings += ((ssr & SSR_FER) != 0) ? 1 : 0;
			// No packet's check comes right with it, and gdb sends that one again.
			return 0;
		}

		if ((ssr & SSR_RDRF) != 0) {
			const uint8_t byte = _ioregs()->rdr;

			_ssr_clear(SSR_RDRF);

			return byte;
		}
	}
}

bool
__pc_link_line_command(uint8_t byte)
{
	if (!__pc_link_core_command(byte)) {
		return false;
	}

	__pc_link_core_receive(&_core, byte);
	_line_finish();

	return true;
}

void
__pc_link_line_put(uint8_t byte)
{
	_line_finish();

	while ((_ioregs()->ssr & SSR_TDRE) == 0) {
	}

	_ioregs()->tdr = byte;
	_ssr_clear(SSR_TDRE);
}

uint32_t
pc_link_rate_get(void)
{
	return _open ? _divisor.rate : 0;
}

void
pc_link_counts_get(pc_link_counts_t *counts)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	*counts = _core.counts;
	cpu_intc_mask_set(mask);
}

bool
pc_link_assets_set(const pc_link_asset_t * const *assets, uint32_t count)
{
	if (count > PC_LINK_ASSETS_MAX) {
		return false;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	_assets = assets;
	_assets_count = (assets == NULL) ? 0 : count;
	(void)memset(_changed, 0, sizeof(_changed));

	_core.assets = _assets;
	_core.assets_count = _assets_count;

	// One that is on its way was checked against the list before this one.
	if (_open && (_core.command == PC_LINK_COMMAND_ASSET) &&
	    (__pc_link_core_waiting(&_core) || (_core.state == PC_LINK_STATE_DONE))) {
		__pc_link_core_cancel(&_core, PC_LINK_STATUS_ASSET);
	}

	cpu_intc_mask_set(mask);

	return true;
}

bool
pc_link_asset_changed(const pc_link_asset_t *asset)
{
	for (uint32_t i = 0; i < _assets_count; i++) {
		const uint32_t bit = 1UL << (i % CHANGED_BITS);

		if ((_assets[i] == asset) && ((_changed[i / CHANGED_BITS] & bit) != 0)) {
			_changed[i / CHANGED_BITS] &= ~bit;
			return true;
		}
	}

	return false;
}
