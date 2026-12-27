/**
 *    Name:         main.c
 *    Description:  The DMAC timing disc (cheviman/saturn-chevoz#324): what an SH-2 DMA transfer takes from the CHCR
 *                  write that starts it to TE read as 1, for 1 to 64 long words in auto-request, cycle steal and
 *                  burst, work RAM-H to work RAM-H through the cache-through area. By the FRT, a row's cycles a
 *                  transfer of a loop of TRANSFERS of them, the same code for every count: what a unit costs is the
 *                  difference between rows, and the row of 1 has the start in it. The control is a loop of 1,000
 *                  cycles' DT/BF, which reads about 1,000.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"dmac_timing 0.1.0 (#324)"

#define REG32(a)		(*(volatile uint32_t *)(a))
// The master's DMAC channel 0 and DMAOR (SH7604 hardware manual 9.2).
#define SAR0			REG32(0xFFFFFF80UL)
#define DAR0			REG32(0xFFFFFF84UL)
#define TCR0			REG32(0xFFFFFF88UL)
#define CHCR0			REG32(0xFFFFFF8CUL)
#define DMAOR			REG32(0xFFFFFFB0UL)
// DM and SM incrementing, TS long word, AR auto-request; TB burst; TE; DE (9.2.4).
#define CHCR_AUTO_LONG		0x00005A00UL
#define CHCR_TB			0x00000010UL
#define CHCR_TE			0x00000002UL
#define CHCR_DE			0x00000001UL
#define DMAOR_DME		0x00000001UL
#define CACHE_THROUGH		0x20000000UL

#define TICK_CYCLES		8
#define TRANSFERS		400
#define COUNTS			7
#define RUNS			8
#define SPIN			250

static const uint32_t _counts[COUNTS] = { 1, 2, 4, 8, 16, 32, 64 };
static uint32_t _source[64] __aligned(16);
static uint32_t _destination[64] __aligned(16);
static uint32_t _stuck;

static uint32_t __noinline
_run(uint32_t units, uint32_t chcr)
{
	const uint32_t from = (uint32_t)_source | CACHE_THROUGH;
	const uint32_t to = (uint32_t)_destination | CACHE_THROUGH;

	cpu_frt_count_set(0);
	for (uint32_t i = 0; i < TRANSFERS; i++) {
		SAR0 = from;
		DAR0 = to;
		TCR0 = units;
		CHCR0 = chcr | CHCR_DE;

		uint32_t polls = 0;

		while (((CHCR0 & CHCR_TE) == 0) && (++polls < 100000)) {
		}
		_stuck += (polls == 100000);
		// TE is cleared by a write of 0 after it was read as 1; DE goes with it.
		CHCR0 = 0;
	}

	return cpu_frt_count_get();
}

static uint32_t __noinline
_control(void)
{
	uint32_t n = SPIN;

	cpu_frt_count_set(0);
	// DT and a taken BF, 4 cycles from the cache: SPIN of them are 1,000.
	__asm__ volatile ("1:\n\tdt %0\n\tbf 1b\n" : "+r" (n) : : "t");

	return cpu_frt_count_get();
}

static uint32_t
_median(uint32_t units, uint32_t chcr)
{
	uint32_t values[RUNS];

	for (uint32_t r = 0; r < RUNS; r++) {
		const uint32_t v = (units == 0) ? _control() : _run(units, chcr);
		uint32_t j = r;

		for (; (j > 0) && (values[j - 1] > v); j--) {
			values[j] = values[j - 1];
		}
		values[j] = v;
	}

	return (values[RUNS / 2 - 1] + values[RUNS / 2]) / 2;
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
	uint32_t steal[COUNTS];
	uint32_t burst[COUNTS];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	(void)DMAOR;
	DMAOR = DMAOR_DME;
	CHCR0 = 0;

	const uint32_t control = _median(0, 0) * TICK_CYCLES;

	for (uint32_t i = 0; i < COUNTS; i++) {
		steal[i] = _median(_counts[i], CHCR_AUTO_LONG) * TICK_CYCLES * 10 / TRANSFERS;
		burst[i] = _median(_counts[i], CHCR_AUTO_LONG | CHCR_TB) * TICK_CYCLES * 10 / TRANSFERS;
	}

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\n\n");
	dbgio_printf("control %lu (about 1000), stuck %lu\n\n", (unsigned long)control, (unsigned long)_stuck);
	dbgio_printf("cycles a transfer, CHCR to TE\n");
	dbgio_printf("longs   cycle steal      burst\n");
	printf("dmac_timing: control %lu stuck %lu\n", (unsigned long)control, (unsigned long)_stuck);
	for (uint32_t i = 0; i < COUNTS; i++) {
		dbgio_printf("%5lu %11lu.%lu %8lu.%lu\n", (unsigned long)_counts[i], (unsigned long)(steal[i] / 10),
		    (unsigned long)(steal[i] % 10), (unsigned long)(burst[i] / 10), (unsigned long)(burst[i] % 10));
		printf("dmac_timing: %lu %lu %lu\n", (unsigned long)_counts[i], (unsigned long)steal[i],
		    (unsigned long)burst[i]);
	}
	printf("dmac_timing: end\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
