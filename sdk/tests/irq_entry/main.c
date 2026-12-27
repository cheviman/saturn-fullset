/**
 *    Name:         main.c
 *    Description:  The interrupt entry disc (cheviman/saturn-chevoz#310): what taking an interrupt costs the master
 *                  SH-2, by the FRT. A DT/BF loop is timed alone and with the WDT's interval interrupt every 512 cycles
 *                  (phi/2): what an interrupt adds is its response time, the handler and RTE. The control is TRAPA with
 *                  the same handler, whose entry the manual gives (8 states), timed against the same loop with a NOP.
 *                  Interrupt less TRAPA is how much longer (or shorter) an interrupt's entry is than TRAPA's less the
 *                  NOP's 1. Cycles, the median of 8 runs.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"irq_entry 0.1.0 (#310)"

#define ITERATIONS		200000UL
#define TRAPS			20000UL
#define RUNS			8
#define TICK_CYCLES		32
#define TRAP_VECTOR		0x3E
// WTCSR's word writes (SH7604 hardware manual 12.2.2, 12.2.4): interval mode, phi/2; TME on and off.
#define WTCSR_RUN		0xA520
#define WTCSR_STOP		0xA500

void ie_handler(void);
void ie_plain(uint32_t iterations);
void ie_nop(uint32_t iterations);
void ie_trapa(uint32_t iterations);

volatile uint32_t ie_count;
volatile uint16_t ie_wtcsr = WTCSR_STOP;

static uint32_t _irq_count;

static uint32_t
_timed(void (*loop)(uint32_t), uint32_t iterations, uint16_t wtcsr)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	ie_count = 0;
	ie_wtcsr = wtcsr;
	cpu_frt_count_set(0);
	regs->wtcntw = CPU_WDT_WTCNT(0);
	regs->wtcsrw = wtcsr;
	loop(iterations);
	regs->wtcsrw = WTCSR_STOP;

	return cpu_frt_count_get();
}

static uint32_t
_median(void (*loop)(uint32_t), uint32_t iterations, uint16_t wtcsr)
{
	uint32_t values[RUNS];

	for (uint32_t r = 0; r < RUNS; r++) {
		const uint32_t v = _timed(loop, iterations, wtcsr);
		uint32_t j = r;

		for (; (j > 0) && (values[j - 1] > v); j--) {
			values[j] = values[j - 1];
		}
		values[j] = v;
		if (wtcsr == WTCSR_RUN) {
			_irq_count = ie_count;
		}
	}

	return (values[RUNS / 2 - 1] + values[RUNS / 2]) / 2;
}

// Hundredths of a cycle an event: ticks more over events.
static int32_t
_each(uint32_t with, uint32_t without, uint32_t events)
{
	if (events == 0) {
		return 0;
	}

	return (int32_t)(((int64_t)((int32_t)with - (int32_t)without) * TICK_CYCLES * 100) / (int64_t)events);
}

static void
_row(const char *label, int32_t x100)
{
	const uint32_t size = (uint32_t)((x100 < 0) ? -x100 : x100);

	dbgio_printf("%-18s %s%lu.%02lu\n", label, (x100 < 0) ? "-" : "", (unsigned long)(size / 100),
	    (unsigned long)(size % 100));
	printf("irq_entry: %s %ld\n", label, (long)x100);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	cpu_wdt_interrupt_priority_set(15);
	// The library's claim of the ITI vector first (it also starts the count, at once stopped), then this handler.
	cpu_wdt_enable();
	cpu_wdt_disable();
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_WDT_ITI, ie_handler);
	cpu_intc_ihr_set((cpu_intc_interrupt_t)TRAP_VECTOR, ie_handler);
	cpu_intc_mask_set(14);

	const uint32_t plain = _median(ie_plain, ITERATIONS, WTCSR_STOP);
	const uint32_t interrupted = _median(ie_plain, ITERATIONS, WTCSR_RUN);
	const uint32_t interrupts = _irq_count;
	const uint32_t nop = _median(ie_nop, TRAPS, WTCSR_STOP);
	const uint32_t trapa = _median(ie_trapa, TRAPS, WTCSR_STOP);
	const uint32_t traps = ie_count;

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	const int32_t irq = _each(interrupted, plain, interrupts);
	const int32_t trap = _each(trapa, nop, TRAPS);

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\n\n");
	dbgio_printf("interrupts %lu, traps %lu of %lu\n", (unsigned long)interrupts, (unsigned long)traps,
	    (unsigned long)TRAPS);
	printf("irq_entry: counts %lu %lu\n", (unsigned long)interrupts, (unsigned long)traps);
	dbgio_printf("cycles each:\n");
	_row("interrupt", irq);
	_row("TRAPA less NOP", trap);
	_row("interrupt - TRAPA", irq - trap);
	dbgio_printf("\nboth: entry + handler + RTE\n");
	printf("irq_entry: end\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
