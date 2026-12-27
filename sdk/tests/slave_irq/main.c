/*
 *    Name:         main.c
 *    Description:  What interrupts the slave SH-2 takes (cheviman/saturn-chevoz#191). The slave puts stubs.sx's
 *                  handler on every vector 40H-7FH of its own table, opens its mask to 0 and, for 8 frames, opens it
 *                  again each time the line counter changes. Shown: by vector, how many times it was taken, at what
 *                  level, its first and last line and TVSTAT at the first. Twice: with the SCU's interrupt mask as
 *                  Janus leaves it, and with every SCU interrupt masked.
 *
 *                  The control: the slave's FRT compare match A, on vector 50H at level 15, at a quarter of a frame,
 *                  so about 32 in 8 frames. A run without them says nothing about the other rows.
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.1.1: the slave __cpu_init started is used as it is: starting it again and notifying
 *                  at once loses the notification, and the disc stays on "running", cheviman/saturn-chevoz#191; the
 *                  second run starts with the control's flag clear, so no match of the first is counted in it),
 *                  26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>
#include <string.h>

#define VECTORS			64
#define VECTOR_FIRST		0x40
#define CONTROL_VECTOR		0x50
#define FRAMES			8
// A quarter of an NTSC frame in the FRT's counts at phi/128, 320 mode (26.8741 MHz / 128 / 59.94 Hz = 3503).
#define CONTROL_COMPARE		875
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define ROWS_A_RUN		9
#define RUNS			2

typedef struct {
	uint32_t count;
	uint16_t first;
	uint16_t last;
	uint16_t level;
	uint16_t tvstat;
} record_t;

extern const uint32_t irq_stubs[VECTORS];

// Written by the slave's stubs through the cache-through address, read by the master the same way.
record_t irq_records[VECTORS] __used;

static volatile uint32_t _slave_done __uncached;
static volatile uint16_t _slave_icr __uncached;
static volatile uint16_t _slave_ipra __uncached;
static volatile uint16_t _slave_iprb __uncached;
static record_t _results[RUNS][VECTORS];

#define TVSTAT_VBLANK		0x0008
#define VDP2_R(x)		(*(volatile uint16_t *)(0x25F80000UL + (x)))

static inline uint16_t
_line(void)
{
	(void)VDP2_R(0x2);	// EXTEN: latches the counters
	return VDP2_R(0xA);	// VCNT
}

static void
_wait_vblank_out(void)
{
	while ((VDP2_R(0x4) & TVSTAT_VBLANK) == 0) {
	}
	while ((VDP2_R(0x4) & TVSTAT_VBLANK) != 0) {
	}
}

static void
_slave_entry(void)
{
	volatile cpu_ioregs_t * const io = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_intc_mask_set(15);

	for (uint32_t i = 0; i < VECTORS; i++) {
		// The BIOS's call writes into the table at the caller's VBR: on the slave, its own.
		cpu_intc_ihr_set(VECTOR_FIRST + i, (cpu_intc_ihr_t)irq_stubs[i]);
	}

	_slave_icr = io->icr;
	_slave_ipra = io->ipra;
	_slave_iprb = io->iprb;

	// The control. The FRT's compare A at phi/128, cleared on the match, vector 50H (VCRC's low byte), level 15
	// (IPRB bits 11-8). SH7604 manual, 11.2 and 5.3.
	const uint16_t iprb = io->iprb;
	const uint16_t vcrc = io->vcrc;

	io->tier = 0x01;
	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);
	io->vcrc = (vcrc & 0xFF00) | CONTROL_VECTOR;
	io->iprb = (iprb & 0xF0FF) | 0x0F00;
	io->ftcsr = 0x01;	// CCLRA
	io->tocr &= ~0x10;	// OCRS: OCRA
	io->ocrah = CONTROL_COMPARE >> 8;
	io->ocral = CONTROL_COMPARE & 0xFF;

	_wait_vblank_out();
	cpu_frt_count_set(0);
	// A match flag left by the run before: FTCSR's flags clear only when written 0 after being read as 1
	// (SH7604 manual, 11.2.5).
	(void)io->ftcsr;
	io->ftcsr = 0x01;
	io->tier = 0x09;	// OCIAE

	uint16_t line = _line();
	uint16_t vblank = VDP2_R(0x4) & TVSTAT_VBLANK;

	cpu_intc_mask_set(0);

	for (uint32_t frame = 0; frame < FRAMES; ) {
		for (;;) {
			const uint16_t now = _line();

			if (now != line) {
				line = now;
				break;
			}
		}
		// The flag of the compare match, cleared here once its interrupt was taken: the stub doesn't.
		if ((io->ftcsr & 0x08) != 0) {
			io->ftcsr = 0x01;
		}
		cpu_intc_mask_set(0);
		// A frame ends at VBLANK-OUT, seen against the last look, so no edge falls between two.
		const uint16_t now_vblank = VDP2_R(0x4) & TVSTAT_VBLANK;

		if ((vblank != 0) && (now_vblank == 0)) {
			frame++;
		}
		vblank = now_vblank;
	}

	cpu_intc_mask_set(15);
	io->tier = 0x01;
	io->iprb = iprb;
	io->vcrc = vcrc;

	_slave_done = 1;
}

static void
_run(record_t *out)
{
	volatile record_t * const shared = (volatile record_t *)((uint32_t)irq_records | CPU_CACHE_THROUGH);

	for (uint32_t i = 0; i < VECTORS; i++) {
		shared[i].count = 0;
		shared[i].first = 0;
		shared[i].last = 0;
		shared[i].level = 0;
		shared[i].tvstat = 0;
	}

	_slave_done = 0;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	while (_slave_done == 0) {
	}

	for (uint32_t i = 0; i < VECTORS; i++) {
		out[i] = shared[i];
	}
}

static void
_print(void)
{
	static const char * const names[RUNS] = {"SCU mask as Janus leaves it", "every SCU interrupt masked"};
	uint32_t row = 1;

	dbgio_printf("\x1b[%lu;2HSLAVE IRQ 0.1.1   8 frames", (unsigned long)row++);
	dbgio_printf("\x1b[%lu;2HICR %04X IPRA %04X IPRB %04X", (unsigned long)row++, _slave_icr, _slave_ipra,
	    _slave_iprb);

	for (uint32_t run = 0; run < RUNS; run++) {
		uint32_t shown = 0;
		uint32_t more = 0;

		row++;
		dbgio_printf("\x1b[%lu;2H%s", (unsigned long)row++, names[run]);
		dbgio_printf("\x1b[%lu;2HVEC LV  COUNT FIRST LAST TVSTAT", (unsigned long)row++);
		for (uint32_t i = 0; i < VECTORS; i++) {
			const record_t * const r = &_results[run][i];

			if (r->count == 0) {
				continue;
			}
			(void)printf("slave_irq run %lu vec %02lX level %u count %lu first %u last %u tvstat %04X\n",
			    (unsigned long)run, (unsigned long)(VECTOR_FIRST + i), r->level, (unsigned long)r->count,
			    r->first, r->last, r->tvstat);
			if (shown == ROWS_A_RUN) {
				more++;
				continue;
			}
			shown++;
			dbgio_printf("\x1b[%lu;2H %02lX %2u %6lu %5u %4u  %04X", (unsigned long)row++,
			    (unsigned long)(VECTOR_FIRST + i), r->level, (unsigned long)r->count, r->first, r->last,
			    r->tvstat);
		}
		if (more != 0) {
			dbgio_printf("\x1b[%lu;2Hand %lu vectors more", (unsigned long)row++, (unsigned long)more);
		}

		const uint32_t control = _results[run][CONTROL_VECTOR - VECTOR_FIRST].count;

		dbgio_printf("\x1b[%lu;2Hcontrol (50H, about 32): %s", (unsigned long)row++,
		    ((control >= 31) && (control <= 33)) ? "OK" : "BAD");
		(void)printf("slave_irq run %lu control %lu\n", (unsigned long)run, (unsigned long)control);
	}
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf("\x1b[1;2HSLAVE IRQ 0.1.1   running");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	_run(_results[0]);

	const uint32_t mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	_run(_results[1]);
	scu_ic_mask_set(mask);

	dbgio_puts("\x1b[2J");
	_print();
	(void)printf("slave_irq done\n");

	for (;;) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, RGB1555(1, 0, 8, 0));
	vdp2_tvmd_display_set();
}
