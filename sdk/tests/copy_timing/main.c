/**
 *    Name:         main.c
 *    Description:  The copy timing disc (cheviman/saturn-chevoz#218, #189): what a copy costs when its source is in the cache
 *                  and when every line of it is a fill, and what a read costs right after a write of the same longword.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: on #34's console run a copy from an uncached source was 7-13% faster on the native than on the console into
 *    high work RAM and 11-23% slower into VDP1 VRAM, and the LZ decoders that read back what they just wrote in VDP1
 *    VRAM 5-13% faster. A whole decoder doesn't say which access is off; these rows do.
 *
 *    COPY, cycles a longword: compress's control_copy of 2 KB from high work RAM. The figure is the whole copy's time
 *    less the half's, over 256 longwords, so what surrounds the loop, the purge and the code's own refill cancel.
 *    "cache" copies a source already in the cache: the control, whose console figures are compress's memcpy control
 *    (6.12 to high work RAM, 12.15 to VDP1 VRAM, 6.19 to VDP2 VRAM), marked ok within 1%. "fill" purges the whole
 *    cache before each copy, so every line of the source is a line fill.
 *
 *    PAIR, cycles an iteration less the NOPs, DT and BF/S: "R" is a read of one longword alone, "W0".."W4" a write of
 *    it, 0, 1, 2 or 4 NOPs and the read. All through the cache-through partition, VDP1 idle and the display off while
 *    measuring.
 *
 *    FETCH, cycles a NOP (cheviman/saturn-chevoz#189): a loop of 8 NOPs run from high and from low work RAM, through
 *    the cache ("cache", 1.00 by the SH7604 manual's table 2.17: the control) and through the cache-through partition
 *    ("off"), where every fetch goes to the bus.
 *
 *    Every figure is the median of 8 runs started at different points of the DRAM refresh (bus_timing 0.3.0).
 */

#include <janus.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VERSION			"copy_timing 0.1.0 (#218 #189)"
#define AT(row, column)		"\x1b[" #row ";" #column "H"
#define CLEAR			"\x1b[H\x1b[2J"

#define COPY_SIZE		2048
#define COPY_LONGS_HALF		(COPY_SIZE / 8)
#define COPIES			32
#define PAIR_N			256
#define TAIL_NOPS		32
#define STARTS			8
#define TICK_CYCLES		8
// DT 1, BF/S taken 2, its slot 1.
#define FRAME_STATES		4
#define MASK			15

#define DEST_COUNT		3
#define KERNEL_COUNT		5

extern void control_copy(void *to, const void *from, uint32_t size);

typedef void (*kernel_t)(uint32_t iterations, volatile void *addr, uint32_t value);

extern void cp_nops(uint32_t iterations);
extern uint8_t cp_nops_end[];

#define FETCH_N			256
#define FETCH_NOPS		8
// The last 64 KB of low work RAM, as bus_timing's: nothing else of the disc is there.
#define FETCH_LWRAM		0x002F0000
#define FETCH_COUNT		2

void cp_read(uint32_t iterations, volatile void *addr, uint32_t value);
void cp_write_read_0(uint32_t iterations, volatile void *addr, uint32_t value);
void cp_write_read_1(uint32_t iterations, volatile void *addr, uint32_t value);
void cp_write_read_2(uint32_t iterations, volatile void *addr, uint32_t value);
void cp_write_read_4(uint32_t iterations, volatile void *addr, uint32_t value);

static const kernel_t _kernels[KERNEL_COUNT] = {
	cp_read, cp_write_read_0, cp_write_read_1, cp_write_read_2, cp_write_read_4
};
// Each kernel's states that aren't the accesses: its gap's NOPs, the write's place in "R", the tail and the frame.
static const uint32_t _kernel_nops[KERNEL_COUNT] = { 1, 0, 1, 2, 4 };
static const char * const _kernel_names[KERNEL_COUNT] = { "R", "W0", "W1", "W2", "W4" };
static const char * const _dest_names[DEST_COUNT] = { "HW", "VDP1", "VDP2" };
static const char * const _dest_names_fetch[FETCH_COUNT] = { "HW", "LW" };
// The console's memcpy control, cycles a longword times 100 (sdk/tests/compress/compress_test.h).
static const int32_t _console_x100[DEST_COUNT] = { 612, 1215, 619 };

static uint32_t _source[COPY_SIZE / 4] __aligned(16);
static uint32_t _dest_hwram[COPY_SIZE / 4] __aligned(16);
static uint32_t _word __aligned(16);

static int32_t _copy_x100[2][DEST_COUNT];
static int32_t _pair_x100[DEST_COUNT][KERNEL_COUNT];
static int32_t _fetch_x100[FETCH_COUNT][2];
// Where the NOP loop runs in high work RAM: its own copy, as the low one.
static uint8_t _fetch_hwram[64] __aligned(16);

// One window: the FRT at phi/8 from 0, only its overflow let in. delay moves the start against the refresh.
static void
_window_begin(uint32_t delay, cpu_perf_t *perf, uint8_t *cpu_mask, uint32_t *scu_mask)
{
	*cpu_mask = cpu_intc_mask_get();
	*scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK);
	for (volatile uint32_t i = 0; i < delay * 13; i++) {
	}
	cpu_frt_count_set(0);
	cpu_perf_clear(perf);
	cpu_perf_start(perf);
}

static uint32_t
_window_end(cpu_perf_t *perf, uint8_t cpu_mask, uint32_t scu_mask)
{
	cpu_perf_stop(perf);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(perf);
}

static uint32_t
_copy_ticks(void *to, uint32_t size, bool fill, uint32_t delay)
{
	cpu_perf_t perf;
	uint8_t cpu_mask;
	uint32_t scu_mask;

	// Twice before: the loop's code and, for the control, the source's lines are in the cache.
	control_copy(to, _source, size);
	control_copy(to, _source, size);
	_window_begin(delay, &perf, &cpu_mask, &scu_mask);
	for (uint32_t k = 0; k < COPIES; k++) {
		if (fill) {
			cpu_cache_purge();
		}
		control_copy(to, _source, size);
	}

	return _window_end(&perf, cpu_mask, scu_mask);
}

static uint32_t
_pair_ticks(kernel_t kernel, volatile void *addr, uint32_t iterations, uint32_t delay)
{
	cpu_perf_t perf;
	uint8_t cpu_mask;
	uint32_t scu_mask;

	kernel(1, addr, 0x12345678);
	_window_begin(delay, &perf, &cpu_mask, &scu_mask);
	kernel(iterations, addr, 0x12345678);

	return _window_end(&perf, cpu_mask, scu_mask);
}

static uint32_t
_fetch_ticks(void (*loop)(uint32_t), uint32_t iterations, uint32_t delay)
{
	cpu_perf_t perf;
	uint8_t cpu_mask;
	uint32_t scu_mask;

	loop(1);
	_window_begin(delay, &perf, &cpu_mask, &scu_mask);
	loop(iterations);

	return _window_end(&perf, cpu_mask, scu_mask);
}

static int32_t
_median(int32_t *values)
{
	for (uint32_t i = 1; i < STARTS; i++) {
		const int32_t v = values[i];
		uint32_t j = i;

		for (; (j > 0) && (values[j - 1] > v); j--) {
			values[j] = values[j - 1];
		}
		values[j] = v;
	}

	return (values[STARTS / 2 - 1] + values[STARTS / 2]) / 2;
}

static void
_measure(void)
{
	void * const dests[DEST_COUNT] = { _dest_hwram, (void *)VDP1_VRAM(0x70000), (void *)VDP2_VRAM(0x40000) };
	volatile void * const words[DEST_COUNT] = {
		(volatile void *)(0x20000000 | (uintptr_t)&_word), (volatile void *)VDP1_VRAM(0x7F000),
		(volatile void *)VDP2_VRAM(0x5F000)
	};
	int32_t values[STARTS];

	for (uint32_t fill = 0; fill < 2; fill++) {
		for (uint32_t d = 0; d < DEST_COUNT; d++) {
			for (uint32_t s = 0; s < STARTS; s++) {
				const int32_t whole = (int32_t)_copy_ticks(dests[d], COPY_SIZE, fill, s);
				const int32_t half = (int32_t)_copy_ticks(dests[d], COPY_SIZE / 2, fill, s);

				values[s] = (whole - half) * TICK_CYCLES * 100 / (COPIES * COPY_LONGS_HALF);
			}
			_copy_x100[fill][d] = _median(values);
		}
	}

	for (uint32_t d = 0; d < DEST_COUNT; d++) {
		for (uint32_t k = 0; k < KERNEL_COUNT; k++) {
			for (uint32_t s = 0; s < STARTS; s++) {
				const int32_t n = (int32_t)_pair_ticks(_kernels[k], words[d], PAIR_N, s);
				const int32_t n2 = (int32_t)_pair_ticks(_kernels[k], words[d], 2 * PAIR_N, s);

				values[s] = (n2 - n) * TICK_CYCLES * 100 / PAIR_N;
			}
			_pair_x100[d][k] = _median(values) -
			    (int32_t)((_kernel_nops[k] + TAIL_NOPS + FRAME_STATES) * 100);
		}
	}
}

static void
_measure_fetch(void)
{
	void * const homes[FETCH_COUNT] = { _fetch_hwram, (void *)FETCH_LWRAM };
	const size_t size = (uintptr_t)cp_nops_end - (uintptr_t)cp_nops;
	int32_t values[STARTS];

	assert(size <= sizeof(_fetch_hwram));
	for (uint32_t h = 0; h < FETCH_COUNT; h++) {
		(void)memcpy(homes[h], (const void *)(uintptr_t)cp_nops, size);
		cpu_cache_purge();

		for (uint32_t off = 0; off < 2; off++) {
			void (*loop)(uint32_t) = (void (*)(uint32_t))((uintptr_t)homes[h] | (off ? 0x20000000 : 0));

			for (uint32_t s = 0; s < STARTS; s++) {
				const int32_t n = (int32_t)_fetch_ticks(loop, FETCH_N, s);
				const int32_t n2 = (int32_t)_fetch_ticks(loop, 2 * FETCH_N, s);

				values[s] = (n2 - n) * TICK_CYCLES * 100 / FETCH_N;
			}
			// An iteration's cycles; cached, DT and BF/S are 3 of them and each of the 9 NOPs 1.
			const int32_t iteration = _median(values);

			_fetch_x100[h][off] = off ? (iteration / (FETCH_NOPS + FRAME_STATES)) :
			    ((iteration - FRAME_STATES * 100) / FETCH_NOPS);
		}
	}
}

static void
_figure(int32_t x100)
{
	dbgio_printf("%3ld.%02ld", (long)(x100 / 100), (long)((x100 < 0 ? -x100 : x100) % 100));
}

static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "COPY, cycles a longword");
	dbgio_printf(AT(4, 1) "dest  cache console      fill");
	for (uint32_t d = 0; d < DEST_COUNT; d++) {
		const int32_t m = _copy_x100[0][d];
		const int32_t off = (m > _console_x100[d]) ? (m - _console_x100[d]) : (_console_x100[d] - m);

		dbgio_printf("\x1b[%lu;1H%-5s", (unsigned long)(5 + d), _dest_names[d]);
		_figure(m);
		dbgio_printf(" ");
		_figure(_console_x100[d]);
		dbgio_printf(" %-4s", (off * 100 <= _console_x100[d]) ? "ok" : "OFF");
		_figure(_copy_x100[1][d]);
	}

	dbgio_printf(AT(10, 1) "PAIR, cycles: read, write+read");
	dbgio_printf(AT(11, 1) "dest      R    W0    W1    W2    W4");
	for (uint32_t d = 0; d < DEST_COUNT; d++) {
		dbgio_printf("\x1b[%lu;1H%-5s", (unsigned long)(12 + d), _dest_names[d]);
		for (uint32_t k = 0; k < KERNEL_COUNT; k++) {
			_figure(_pair_x100[d][k]);
		}
	}
	dbgio_printf(AT(15, 1) "W1 = write, 1 NOP, read of it");
	dbgio_printf(AT(17, 1) "FETCH of a NOP loop: per instruction");
	dbgio_printf(AT(18, 1) "from  cache(1.00)    off");
	for (uint32_t h = 0; h < FETCH_COUNT; h++) {
		dbgio_printf("\x1b[%lu;1H%-5s", (unsigned long)(19 + h), _dest_names_fetch[h]);
		_figure(_fetch_x100[h][0]);
		dbgio_printf(" %-4s", ((_fetch_x100[h][0] >= 99) && (_fetch_x100[h][0] <= 101)) ? "ok" : "OFF");
		_figure(_fetch_x100[h][1]);
	}
	dbgio_printf(AT(22, 1) "one photo of this page");
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	for (uint32_t i = 0; i < COPY_SIZE / 4; i++) {
		_source[i] = i * 0x01010101 + 1;
	}

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();
	_measure();
	_measure_fetch();
	vdp2_tvmd_display_set();

	for (uint32_t d = 0; d < DEST_COUNT; d++) {
		printf("copy_timing: %s copy cache %ld fill %ld (x100)\n", _dest_names[d], (long)_copy_x100[0][d],
		    (long)_copy_x100[1][d]);
		for (uint32_t k = 0; k < KERNEL_COUNT; k++) {
			printf("copy_timing: %s %s %ld (x100)\n", _dest_names[d], _kernel_names[k], (long)_pair_x100[d][k]);
		}
	}

	for (uint32_t h = 0; h < FETCH_COUNT; h++) {
		printf("copy_timing: %s fetch cache %ld off %ld (x100)\n", _dest_names_fetch[h], (long)_fetch_x100[h][0],
		    (long)_fetch_x100[h][1]);
	}

	_page();
	_screen_show();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
	vdp2_tvmd_display_set();
}
