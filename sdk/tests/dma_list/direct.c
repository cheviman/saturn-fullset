/**
 *    Name:         direct.c
 *    Description:  The Janus discs of #795, #796, #797 and #800: Janus's direct copy, scu_dma_transfer, into VDP2 VRAM
 *                  and into work RAM-H with counts 1 to 8, 12 and 16, every byte of each destination and of the
 *                  guards around it checked; one transfer of 7104 bytes through the frame's list; a queue's refusals
 *                  past 100000H; the queue's allocators; and vdp_dma_enqueue's answer for a list without room (#809).
 *                  sdk/tests/dma_list.py reads what the disc writes to its debug port.
 *    Version:      0.3.1
 *    Created:      15-12-2026
 *    Modified:     15-12-2026 (0.2.0: the list full, #809)
 *                  16-12-2026 (0.2.1: the log lines' functions in check.h)
 *                  24-12-2026 (0.3.0: the list's table in the program's memory, #1025)
 *                  29-12-2026 (0.3.1: the direct 7104's registers by hand, the calls asserting it now, and the
 *                  old control asking for no part a full list has no room for, #1154)
 *    Author:       Sebastian Toyos
 *
 *    The direct copies (#795) take the write address add value of their destination: 2 bytes on the B-bus, 4 in work
 *    RAM-H. The controls, one disc each (CMakeLists.txt), make them with the handle scu_dma_transfer had before #795
 *    and one step for every destination: DMA_DIRECT_STRIDE_2, 2 bytes, where on the console the copies of more than 4
 *    bytes into work RAM-H don't arrive whole (spec/sgl/system.md, slTransferEntry) and on the native they do until
 *    #785; DMA_DIRECT_STRIDE_4, 4 bytes, where the copies of more than 2 bytes into VDP2 VRAM can't: the B-bus takes
 *    16 bits a write and adds the step after each (SCU User's Manual, p. 43, Figure 2.10 p. 26).
 *
 *    #796: one transfer of 7104 bytes queued as it is (vdp_dma_xfer_enqueue) and one through vdp_dma_enqueue, which
 *    must take one request of the queue, not the two of a 4 KB split; both copied whole at the V-blank-in. The known
 *    case beside them: the same count direct on level 1, whose byte count has 12 bits in direct mode, moves 3008.
 *    #797: a queue of the test's own takes 100000H bytes and refuses 0, 100001H and SIZE_MAX. #800: the queue's
 *    internal allocator calls take the functions they are given, for the table too.
 *    #809: with the list full, or without room for every transfer of a split copy, vdp_dma_enqueue returns false and
 *    queues nothing of it. The control, dma_direct_enqueue_old, calls it as it was before: a refused part dropped and
 *    nothing returned, so its caller could only take the copy as queued.
 *
 *    The log, one line each: "start <disc>", then "ok <check>" or "bad <check> <field>=<value>...", then
 *    "end <bad lines>".
 */

#include <janus.h>

#include "check.h"

#include <malloc.h>
#include <stddef.h>
#include <stdlib.h>

#if defined(DMA_DIRECT_STRIDE_2)
#define DISC_NAME "dma_direct_stride2"
#define CONTROL_STRIDE SCU_DMA_STRIDE_2_BYTES
#elif defined(DMA_DIRECT_STRIDE_4)
#define DISC_NAME "dma_direct_stride4"
#define CONTROL_STRIDE SCU_DMA_STRIDE_4_BYTES
#elif defined(DMA_DIRECT_ENQUEUE_OLD)
#define DISC_NAME "dma_direct_enqueue_old"
#else
#define DISC_NAME "dma_direct"
#endif

/* The SCU DMA level of the direct copies: 0, as libsgl's DMA_ScuMemCopy and the blend sample use; the frame's list
 * runs on level 1 */
#define DIRECT_LEVEL (0)

/* The counts the direct copies ask for: 1 to 8, 12 and 16 */
static const uint32_t _counts[] = { 1, 2, 3, 4, 5, 6, 7, 8, 12, 16 };
#define COUNT_COUNT (sizeof(_counts) / sizeof(_counts[0]))

/* Each destination is a region of 32 bytes: the copy at byte 8, the rest guard bytes, so a byte written before the
 * copy, past it or over it shows */
#define REGION_BYTES  (32)
#define REGION_OFFSET (8)
#define GUARD         (0xEE)

/* The regions in VDP2 VRAM: bank B1's last 16 KB, which no plane of this program shows (it shows only the back colour,
 * at bank B1's last word, user_init). The destination of copy i into VDP2 VRAM from 0x1C000, the source of copy i
 * into work RAM-H from 0x1D000, a region each: SCU DMA doesn't copy work RAM-H to work RAM-H (spec/sgl/system.md,
 * slTransferEntry; #286), and the console reads VDP2 VRAM by DMA (the same section's copies into work RAM-H) */
#define V2_REGION(i) (VDP2_VRAM_ADDR(3, 0x01C000 + REGION_BYTES * (i)))
#define V2_SRC(i)    (VDP2_VRAM_ADDR(3, 0x01D000 + REGION_BYTES * (i)))
/* The destination of copy i into work RAM-H, and the source of copy i into VDP2 VRAM */
static uint8_t _wh_dst[COUNT_COUNT][REGION_BYTES] __aligned(16);
static uint8_t _wh_src[COUNT_COUNT][REGION_BYTES] __aligned(16);

/* #198's copy: 7104 bytes, of which a 12-bit byte count moves 3008 (7104 & 0xFFF: what a direct transfer of level 1
 * moves, its byte count having 12 bits in direct mode, Sega Saturn Technical Bulletin #39, Figure 1; SCU User's
 * Manual p. 42) */
#define BIG_BYTES (7104)
#define BIG_WRAP  (3008)
/* Guard bytes before and after each big copy */
#define BIG_GUARD         (16)
#define BIG_REGION_BYTES  (BIG_BYTES + 2 * BIG_GUARD)
/* The three big regions: VDP2 VRAM bank B0, which this program doesn't show */
#define BIG_V2_XFER   VDP2_VRAM_ADDR(2, 0x000000)
#define BIG_V2_ENQ    VDP2_VRAM_ADDR(2, 0x004000)
#define BIG_V2_DIRECT VDP2_VRAM_ADDR(2, 0x008000)
/* The big copies' source: byte b is b ^ (b >> 8) ^ 5AH, so no two neighbours are the same and a byte out of place
 * shows */
static uint8_t _big_src[BIG_BYTES] __aligned(16);

/* The most bytes one entry of an indirect table moves on any level (Technical Bulletin #39, Figure 1), the test's
 * own value, not Janus's */
#define QUEUE_LEN_MAX (0x100000UL)
/* A queue's first table holds 16 transfers of 12 bytes, 192 bytes, which Sega's bulletin on the SCU (No. 25) puts
 * on a 256-byte boundary ("252 bytes or less") */
#define QUEUE_FIRST_COUNT (16)
#define TABLE_BYTES_16    (192)
#define TABLE_ALIGN_16    (256)

/* The list's room for _part_enqueue_full's checks */
#define FULL_ROOM (4)
/* A split copy of two transfers, one past VDP_DMA_XFER_MAX */
#define SPLIT_BYTES (QUEUE_LEN_MAX + 1)

/* Every CPU write and read of work RAM-H that a DMA reads or writes goes through it, so neither side sees the cache.
 * The SH-2's cache writes through, so a local array the CPU just wrote reads the same through it */
#define WH_THROUGH(p) ((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

#if defined(DMA_DIRECT_ENQUEUE_OLD)
/* vdp_dma_enqueue as it was before #809 (dfdfeefc's vdp_sync.c): each part asked for on its own, a refused one
 * dropped and nothing returned, so its caller could only take the copy as queued */
static bool
_enqueue(void *dst, const void *src, size_t len)
{
	while (len > 0) {
		const size_t part = (len > VDP_DMA_XFER_MAX) ? VDP_DMA_XFER_MAX : len;

		/* A full list dropped the part without looking at it; vdp_dma_xfer_enqueue now asserts a part that runs
		 * out of its memory (#1154), as SIZE_MAX's do, so a part there is no room for isn't asked for */
		if (vdp_dma_count_get() < vdp_dma_capacity_get()) {
			(void)vdp_dma_xfer_enqueue(dst, src, part);
		}

		dst = (uint8_t *)dst + part;
		src = (const uint8_t *)src + part;
		len -= part;
	}

	return true;
}
#else
#define _enqueue vdp_dma_enqueue
#endif

/* Waits for the V-blank-in that runs the list: vdp2_sync_wait returns after vdp_sync.c's V-blank-in handler, which
 * runs the list and waits for its end */
static void
_frame_end(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp1_env_default_set();

	vdp2_tvmd_display_set();
}

/* VDP2 VRAM is read and written a longword at a time, through the B-bus's 32-bit access (main.c's) */
static void
_v2_fill(uintptr_t region, uint32_t bytes, const uint8_t *data)
{
	for (uint32_t i = 0; i < bytes; i += 4) {
		const uint32_t value = ((uint32_t)data[i] << 24) | ((uint32_t)data[i + 1] << 16) |
		    ((uint32_t)data[i + 2] << 8) | (uint32_t)data[i + 3];

		*(volatile uint32_t *)(region + i) = value;
	}
}

/* A VDP2 VRAM region all guard bytes (bytes a multiple of 4) */
static void
_v2_guard(uintptr_t region, uint32_t bytes)
{
	for (uint32_t i = 0; i < bytes; i += 4) {
		*(volatile uint32_t *)(region + i) = (uint32_t)GUARD * 0x01010101UL;
	}
}

static uint8_t
_v2_byte(uintptr_t region, uint32_t i)
{
	const uint32_t value = *(volatile uint32_t *)(region + (i & ~3UL));

	return (uint8_t)(value >> ((3 - (i & 3)) * 8));
}

/* A check's name: prefix, then n in decimal ("v2 12") */
static void
_name(char *name, const char *prefix, uint32_t n)
{
	char digits[11];
	uint32_t i;
	i = sizeof(digits) - 1;
	digits[i] = '\0';

	do {
		digits[--i] = (char)('0' + (n % 10));
		n /= 10;
	} while (n != 0);

	while (*prefix != '\0') {
		*name++ = *prefix++;
	}

	while (digits[i] != '\0') {
		*name++ = digits[i++];
	}

	*name = '\0';
}

/* Copy i's byte b: the low nibble tells the 16 bytes of a copy apart, so a byte that lands in another's place is
 * seen */
static uint8_t
_pattern(uint32_t i, uint32_t b)
{
	return (uint8_t)(((i + 1) << 4) | (b & 0x0F));
}

/* Reads every byte of the region (from VDP2 VRAM when v2, else work RAM-H through WH_THROUGH); byte k must be
 * src[k - offset] when offset <= k < offset + copied, GUARD otherwise. src is read through WH_THROUGH when it is in
 * work RAM-H; for VDP2 VRAM sources the caller passes a local copy of what it wrote. Prints "ok <name>" or
 * "bad <name> at=<first wrong k> got=<hex2> want=<hex2> wrong=<count>" and counts _bad */
static void
_region_check(const char *name, bool v2, uintptr_t base, uint32_t region_bytes, uint32_t offset,
    uint32_t copied, const uint8_t *src)
{
	uint32_t wrong;
	wrong = 0;

	uint32_t first;
	first = 0;

	for (uint32_t k = 0; k < region_bytes; k++) {
		const uint8_t got = v2 ? _v2_byte(base, k) : *WH_THROUGH(base + k);
		const uint8_t want = ((k >= offset) && (k < (offset + copied))) ? *WH_THROUGH(src + (k - offset)) : GUARD;

		if (got != want) {
			if (wrong == 0) {
				first = k;
			}

			wrong++;
		}
	}

	if (wrong == 0) {
		_print("ok ");
		_print(name);
		_print("\n");

		return;
	}

	_bad++;

	const uint8_t got = v2 ? _v2_byte(base, first) : *WH_THROUGH(base + first);
	const uint8_t want = ((first >= offset) && (first < (offset + copied))) ? *WH_THROUGH(src + (first - offset)) :
	    GUARD;

	_print("bad ");
	_print(name);
	_print(" at=");
	_print_dec(first);
	_print(" got=");
	_print_hex(got, 2);
	_print(" want=");
	_print_hex(want, 2);
	_print(" wrong=");
	_print_dec(wrong);
	_print("\n");
}

/* One direct copy on DIRECT_LEVEL with interrupts masked, so no V-blank-in transfer comes between the start and the
 * wait */
static void
_direct(void *dst, const void *src, size_t len)
{
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

#ifdef CONTROL_STRIDE
	/* The handle scu_dma_transfer had before #795, with the control's write step for every destination */
	const scu_dma_handle_t handle = {
		.dnr  = CPU_CACHE_THROUGH | (uintptr_t)src,
		.dnw  = (uintptr_t)dst,
		.dnc  = len,
		.dnad = SCU_DMA_DNAD_RA | CONTROL_STRIDE,
		.dnmd = SCU_DMA_DNMD_RUP | SCU_DMA_DNMD_WUP
	};
	scu_dma_config_set(DIRECT_LEVEL, SCU_DMA_START_FACTOR_ENABLE, &handle, NULL);
	scu_dma_level_end_set(DIRECT_LEVEL, NULL, NULL);
	scu_dma_level_fast_start(DIRECT_LEVEL);
#else
	scu_dma_transfer(DIRECT_LEVEL, dst, src, len);
#endif

	scu_dma_transfer_wait(DIRECT_LEVEL);

	cpu_intc_mask_set(sr_mask);
}

/* For each count: a direct copy into VDP2 VRAM and one into work RAM-H, each checked byte by byte */
static void
_part_direct(void)
{
	char name[16];

	for (uint32_t i = 0; i < COUNT_COUNT; i++) {
		const uint32_t c = _counts[i];

		/* Into VDP2 VRAM: the region all guard, the source the pattern */
		_v2_guard(V2_REGION(i), REGION_BYTES);

		for (uint32_t b = 0; b < REGION_BYTES; b++) {
			*WH_THROUGH(&_wh_src[i][b]) = _pattern(i, b);
		}

		_direct((void *)(V2_REGION(i) + REGION_OFFSET), _wh_src[i], c);

		_name(name, "v2 ", c);
		_region_check(name, true, V2_REGION(i), REGION_BYTES, REGION_OFFSET, c, _wh_src[i]);

		/* Into work RAM-H: the region all guard, the source in VDP2 VRAM the pattern, a local copy kept for the
		 * check */
		for (uint32_t b = 0; b < REGION_BYTES; b++) {
			*WH_THROUGH(&_wh_dst[i][b]) = GUARD;
		}

		uint8_t local_src[REGION_BYTES];

		for (uint32_t b = 0; b < REGION_BYTES; b++) {
			local_src[b] = _pattern(i, b);
		}

		_v2_fill(V2_SRC(i), REGION_BYTES, local_src);

		_direct(&_wh_dst[i][REGION_OFFSET], (const void *)V2_SRC(i), c);

		_name(name, "wh ", c);
		_region_check(name, false, (uintptr_t)_wh_dst[i], REGION_BYTES, REGION_OFFSET, c, local_src);
	}
}

/* A queue of its own, never transferred: checks the limits dma_queue_enqueue accepts (#797) */
static void
_part_queue_limits(void)
{
	dma_queue_t q;
	dma_queue_init(&q);

	int rc;

	/* len 0: refused, as a count of 0 was already refused (#788): the known case */
	rc = dma_queue_enqueue(&q, (void *)BIG_V2_XFER, _big_src, 0);
	_check(rc == -1, "queue 0", "rc", (uint32_t)rc);

	/* len QUEUE_LEN_MAX: accepted, the entry holds it */
	rc = dma_queue_enqueue(&q, (void *)BIG_V2_XFER, _big_src, QUEUE_LEN_MAX);
	_check(rc == 0, "queue 100000H", "rc", (uint32_t)rc);
	_check(q.xfer_table[0].len == QUEUE_LEN_MAX, "queue 100000H len", "len", q.xfer_table[0].len);

	/* len QUEUE_LEN_MAX + 1: refused */
	rc = dma_queue_enqueue(&q, (void *)BIG_V2_XFER, _big_src, QUEUE_LEN_MAX + 1);
	_check(rc == -1, "queue 100001H", "rc", (uint32_t)rc);

	/* len SIZE_MAX: refused */
	rc = dma_queue_enqueue(&q, (void *)BIG_V2_XFER, _big_src, SIZE_MAX);
	_check(rc == -1, "queue max", "rc", (uint32_t)rc);

	_check(dma_queue_count_get(&q) == 1, "queue count", "count", (uint32_t)dma_queue_count_get(&q));

	dma_queue_clear(&q);
	dma_queue_deinit(&q);
}

/* libjanus's internal calls (kernel/sys/dma-queue-internal.h is not a public header), as #800 leaves them */
extern dma_queue_t *__dma_queue_request_alloc(void *(*malloc_func)(size_t), void *(*memalign_func)(size_t, size_t));
extern void __dma_queue_request_free(dma_queue_t *queue, void (*free_func)(void *));

/* Counting wrappers over libc's malloc, memalign and free */
static uint32_t _malloc_calls;
static uint32_t _memalign_calls;
static size_t _last_align;
static size_t _last_size;
static void *_last_memalign_ptr;
static uint32_t _free_calls;
static void *_free_first;
static void *_free_second;

static void *
_count_malloc(size_t size)
{
	_malloc_calls++;

	return malloc(size);
}

static void *
_count_memalign(size_t align, size_t size)
{
	_memalign_calls++;
	_last_align = align;
	_last_size = size;
	_last_memalign_ptr = memalign(align, size);

	return _last_memalign_ptr;
}

static void
_count_free(void *ptr)
{
	_free_calls++;

	if (_free_calls == 1) {
		_free_first = ptr;
	} else if (_free_calls == 2) {
		_free_second = ptr;
	}

	free(ptr);
}

/* Checks that __dma_queue_request_alloc allocates through the given functions and __dma_queue_request_free frees
 * the table and the queue struct (#800) */
static void
_part_queue_alloc(void)
{
	_malloc_calls = 0;
	_memalign_calls = 0;
	_last_align = 0;
	_last_size = 0;
	_last_memalign_ptr = NULL;
	_free_calls = 0;
	_free_first = NULL;
	_free_second = NULL;

	dma_queue_t * const q = __dma_queue_request_alloc(_count_malloc, _count_memalign);

	_check(q != NULL && _malloc_calls == 1, "alloc queue", "calls", _malloc_calls);

	if (q == NULL) {
		_check(false, "alloc memalign", "calls", _memalign_calls);
		_check(false, "alloc boundary", "align", (uint32_t)_last_align);
		_check(false, "alloc size", "size", (uint32_t)_last_size);
		_check(false, "alloc table", "table", (uint32_t)(uintptr_t)NULL);
		return;
	}

	_check(_memalign_calls == 1, "alloc memalign", "calls", _memalign_calls);
	_check(_last_align == TABLE_ALIGN_16, "alloc boundary", "align", (uint32_t)_last_align);
	_check(_last_size == TABLE_BYTES_16, "alloc size", "size", (uint32_t)_last_size);
	_check(q->xfer_table == _last_memalign_ptr, "alloc table", "table", (uint32_t)(uintptr_t)q->xfer_table);

	void * const table = q->xfer_table;

	__dma_queue_request_free(q, _count_free);

	_check(_free_calls == 2, "free calls", "calls", _free_calls);
	_check(_free_first == table, "free table", "first", (uint32_t)(uintptr_t)_free_first);
	_check(_free_second == q, "free queue", "second", (uint32_t)(uintptr_t)_free_second);
}

/* The three big regions all GUARD, _big_src filled through WH_THROUGH; then the xfer and enqueue checks, the frame
 * end, the region checks, and the known direct case at level 1 (#796) */
static void
_part_big(void)
{
	_v2_guard(BIG_V2_XFER, BIG_REGION_BYTES);
	_v2_guard(BIG_V2_ENQ, BIG_REGION_BYTES);
	_v2_guard(BIG_V2_DIRECT, BIG_REGION_BYTES);

	for (uint32_t b = 0; b < BIG_BYTES; b++) {
		*WH_THROUGH(&_big_src[b]) = (uint8_t)((b ^ (b >> 8)) ^ 0x5A);
	}

	/* Enqueue the big copy with interrupts masked, so no V-blank-in runs between the two enqueues */
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	const uint32_t before = vdp_dma_count_get();
	const bool ok = vdp_dma_xfer_enqueue((void *)(BIG_V2_XFER + BIG_GUARD), _big_src, BIG_BYTES);
	const uint32_t after_xfer = vdp_dma_count_get();
	const bool enq_ok = _enqueue((void *)(BIG_V2_ENQ + BIG_GUARD), _big_src, BIG_BYTES);
	const uint32_t after_enq = vdp_dma_count_get();

	cpu_intc_mask_set(sr_mask);

	_check(ok && after_xfer == before + 1, "xfer 7104 queued", "count", after_xfer - before);
	_check(enq_ok && after_enq == after_xfer + 1, "enqueue 7104 count", "requests", after_enq - after_xfer);

	_frame_end();

	_region_check("xfer 7104", true, BIG_V2_XFER, BIG_REGION_BYTES, BIG_GUARD, BIG_BYTES, _big_src);
	_region_check("enqueue 7104", true, BIG_V2_ENQ, BIG_REGION_BYTES, BIG_GUARD, BIG_BYTES, _big_src);

	/* The known case: level 1 in direct mode, not _direct: the same in every disc */
	const uint32_t sr_mask2 = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	/* The registers by hand, scu_dma_transfer's values: the calls assert a count past the level's (#1154) */
	volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

	scu_ioregs->levels[1].dnen = 0;
	scu_ioregs->levels[1].dnr = CPU_CACHE_THROUGH | (uintptr_t)_big_src;
	scu_ioregs->levels[1].dnw = BIG_V2_DIRECT + BIG_GUARD;
	scu_ioregs->levels[1].dnc = BIG_BYTES;
	scu_ioregs->levels[1].dnad = SCU_DMA_DNAD_RA | SCU_DMA_STRIDE_2_BYTES;
	scu_ioregs->levels[1].dnmd = SCU_DMA_START_FACTOR_ENABLE;
	scu_ioregs->levels[1].dnen = SCU_DMA_DNEN_EN | SCU_DMA_DNEN_GO;
	while (scu_dma_level_busy(1) != 0) {
	}

	cpu_intc_mask_set(sr_mask2);

	/* copied BIG_WRAP: the bytes past 3008 must keep their guard */
	_region_check("direct 7104", true, BIG_V2_DIRECT, BIG_REGION_BYTES, BIG_GUARD, BIG_WRAP, _big_src);
}

/* #1025: the list's table in the program's memory, on dma_queue_table_align(GIVEN_ROOM)'s boundary */
#define GIVEN_ROOM	32
static scu_dma_xfer_t _given_table[GIVEN_ROOM] __aligned(512);

/* #809: the frame's list full, or without room for every transfer of a split copy. vdp_dma_enqueue says whether it
 * queued the copy, and queues the whole of it or nothing. It masks interrupts for good, so the V-blank-in never runs
 * the list again: the copies queued here are never made (they would read past _big_src). Last part of main */
static void
_part_enqueue_full(void)
{
	cpu_intc_mask_set(15);

	const bool sized = vdp_dma_capacity_set(FULL_ROOM);
	_check(sized && vdp_dma_count_get() == 0, "full: room", "count", vdp_dma_count_get());

	for (uint32_t i = 0; i < (FULL_ROOM - 1); i++) {
		(void)vdp_dma_xfer_enqueue((void *)BIG_V2_ENQ, _big_src, 4);
	}

	/* The known case: the last request of the list is taken */
	bool queued = _enqueue((void *)BIG_V2_ENQ, _big_src, 4);
	_check(queued && vdp_dma_count_get() == FULL_ROOM, "full: last request", "count", vdp_dma_count_get());

	/* The list full */
	queued = _enqueue((void *)BIG_V2_ENQ, _big_src, 4);
	_check(!queued && vdp_dma_count_get() == FULL_ROOM, "full: refused", "queued", queued);

	/* Nothing to copy takes no request */
	queued = _enqueue((void *)BIG_V2_ENQ, _big_src, 0);
	_check(queued && vdp_dma_count_get() == FULL_ROOM, "full: 0 bytes", "count", vdp_dma_count_get());

	/* A split copy of two transfers with room for one: none of it is queued */
	(void)vdp_dma_capacity_set(FULL_ROOM + 1);
	queued = _enqueue((void *)BIG_V2_ENQ, _big_src, SPLIT_BYTES);
	_check(!queued && vdp_dma_count_get() == FULL_ROOM, "split: refused", "count", vdp_dma_count_get());

	/* With room for two, both of its transfers */
	(void)vdp_dma_capacity_set(FULL_ROOM + 2);
	const uint32_t before = vdp_dma_count_get();
	queued = _enqueue((void *)BIG_V2_ENQ, _big_src, SPLIT_BYTES);
	_check(queued && vdp_dma_count_get() == before + 2, "split: queued", "count", vdp_dma_count_get());

	/* A length near the address space's: the requests it takes don't wrap past 32 bits to few, or to none. One
	 * request of room left, so a wrapped count would be taken */
	(void)vdp_dma_capacity_set(vdp_dma_count_get() + 1);
	const uint32_t before_huge = vdp_dma_count_get();
	queued = _enqueue((void *)BIG_V2_ENQ, _big_src, SIZE_MAX);
	_check(!queued && vdp_dma_count_get() == before_huge, "huge: refused", "count", vdp_dma_count_get());

	/* #1025: the list in the program's own memory. A table with less room than what the list holds is refused, and one
	 * with more takes what it holds, in its order, and the next request */
	const uint32_t held = vdp_dma_count_get();
	const uint32_t capacity = vdp_dma_capacity_get();
	bool given = vdp_dma_table_set(_given_table, held - 1);
	_check(!given && vdp_dma_count_get() == held && vdp_dma_capacity_get() == capacity, "table: refused",
	    "capacity", vdp_dma_capacity_get());

	given = vdp_dma_table_set(_given_table, GIVEN_ROOM);
	_check(given && vdp_dma_count_get() == held && vdp_dma_capacity_get() == GIVEN_ROOM &&
	    _given_table[0].dst == BIG_V2_ENQ && _given_table[0].len == 4, "table: taken", "count", vdp_dma_count_get());

	queued = vdp_dma_xfer_enqueue((void *)BIG_V2_ENQ, _big_src, 8);
	_check(queued && _given_table[held].len == 8, "table: next", "len", _given_table[held].len);

	/* And back in the heap's, with what the program's memory held */
	given = vdp_dma_capacity_set(GIVEN_ROOM + 1);
	_check(given && vdp_dma_count_get() == held + 1, "table: left", "count", vdp_dma_count_get());
}

int
main(void)
{
	/* Whatever Janus's start queued goes out first, so the list is empty here */
	_frame_end();

	_print("start " DISC_NAME "\n");

	_part_direct();
	_part_queue_limits();
	_part_queue_alloc();
	_part_big();
	_part_enqueue_full();

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}
