/**
 *    Name:         main.c
 *    Description:  The Janus discs of #788: the frame's transfer list (vdp.h's vdp_dma_*) given room for 20, copies
 *                  into VDP2 VRAM and into work RAM-H with counts 1 to 8 and 12, every byte of each destination and
 *                  of the guards around it checked after the V-blank-in that copies them. sdk/tests/dma_list.py
 *                  reads what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Two frames of 20 copies each, then a 21st call. Frame 1 alternates the destinations (a copy into VDP2 VRAM, one
 *    into work RAM-H, for each count), so with each copy's write address add value from its destination the list
 *    runs as 18 stretches of one copy; frame 2 groups them (the nine into VDP2 VRAM, then the nine into work RAM-H),
 *    three stretches, the second moved to the table's start (dma-queue-internal.c's __dma_queue_transfer). Each
 *    frame's last two copies fill the list to its 20. A count of 0 is asked for first, with room, and must be
 *    refused; the 21st call must be refused; neither may write its destination.
 *
 *    The controls, one disc each (CMakeLists.txt): DMA_LIST_STRIDE_2 gives every copy the 2-byte step, SGL's (D2AD
 *    0101, spec/sgl/system.md, slTransferEntry), where on the console the copies of more than 4 bytes into work
 *    RAM-H don't arrive whole; DMA_LIST_STRIDE_4 gives every copy the 4-byte step, where the copies of more than 2
 *    bytes into VDP2 VRAM can't arrive whole: the B-bus takes 16 bits a write and the address add value after each
 *    one (SCU User's Manual, p. 43, Figure 2.10 p. 26).
 *
 *    The log, one line each: "start <disc>", then "ok <check>" or "bad <check> <field>=<value>...", then
 *    "end <bad lines>".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

#if defined(DMA_LIST_STRIDE_2)
#define DISC_NAME "dma_list_stride2"
#elif defined(DMA_LIST_STRIDE_4)
#define DISC_NAME "dma_list_stride4"
#else
#define DISC_NAME "dma_list"
#endif

/* The list's room: SGL's 20 (spec/sgl/system.md, "The transfer list takes at most 240 bytes at TransList") */
#define LIST_ROOM (20)

/* The counts #788 asks for: 1 to 8 and 12, the ones spec/sgl/system.md measured on the console */
static const uint8_t _counts[] = { 1, 2, 3, 4, 5, 6, 7, 8, 12 };
#define COUNT_COUNT (sizeof(_counts) / sizeof(_counts[0]))
/* The longest copy: the sources' size */
#define COPY_MAX (12)
/* The fill copies that take the list from 18 to its 20: 4 bytes into VDP2 VRAM each */
#define FILL_COUNT (LIST_ROOM - (2 * COUNT_COUNT))
#define FILL_BYTES (4)

/* Each destination is a region of 32 bytes: the copy at byte 8, the rest guard bytes, so a byte written before the
 * copy, past it or over it shows */
#define REGION_BYTES  (32)
#define REGION_OFFSET (8)
#define GUARD         (0xEE)

/* The regions in VDP2 VRAM: bank B1's last 8 KB, which no plane of this program shows (it shows only the back
 * colour, at bank B1's last word, user_init). The destinations from 0x1E000, a region each; the sources of the copies
 * into work RAM-H from 0x1D000, COPY_MAX bytes each, a longword apart */
#define V2_DST_REGIONS (COUNT_COUNT + FILL_COUNT + 1)
#define V2_DST(i)      (VDP2_VRAM_ADDR(3, 0x01E000) + ((i) * REGION_BYTES))
#define V2_SRC(i)      (VDP2_VRAM_ADDR(3, 0x01D000) + ((i) * 16))
/* The regions in work RAM-H: the copies into it, then the refused calls' destinations */
#define WH_DST_REGIONS (COUNT_COUNT + 2)
#define WH_ZERO        (COUNT_COUNT)
#define WH_FULL        (COUNT_COUNT + 1)
/* The 21st call's destination is the last region in VDP2 VRAM */
#define V2_FULL        (COUNT_COUNT + FILL_COUNT)

static uint8_t _wh_dst[WH_DST_REGIONS][REGION_BYTES] __aligned(16);
static uint8_t _wh_src[COUNT_COUNT + FILL_COUNT][16] __aligned(16);

static uint32_t _bad;

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

static void
_print_hex(uint32_t value, uint32_t digits)
{
	char text[9];

	for (uint32_t i = 0; i < digits; i++) {
		const uint32_t nibble = (value >> ((digits - 1 - i) * 4)) & 0xF;

		text[i] = (char)((nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10));
	}

	text[digits] = '\0';
	_print(text);
}

static void
_print_dec(uint32_t value)
{
	char text[11];
	uint32_t i;
	i = sizeof(text) - 1;
	text[i] = '\0';

	do {
		text[--i] = (char)('0' + (value % 10));
		value /= 10;
	} while (value != 0);

	_print(&text[i]);
}

/* "<frame> <what> <n>": frame 0 is the checks outside a frame */
static void
_print_name(uint32_t frame, const char *what, uint32_t n)
{
	_print("frame");
	_print_dec(frame);
	_print(" ");
	_print(what);
	_print(" ");
	_print_dec(n);
}

/* A byte of a copy's source: the low nibble the byte's place (below 12, never E, so never the guard), the high one
 * the copy and the frame, so a byte of another copy or of the other frame shows */
static uint8_t
_pattern(uint32_t frame, uint32_t copy, uint32_t k)
{
	return (uint8_t)((((copy + (7 * frame)) & 0xF) << 4) | k);
}

/* VDP2 VRAM is read and written a longword at a time, through the B-bus's 32-bit access; work RAM-H through the
 * cache-through addresses, the SCU's writes not being in the CPU's cache */
static void
_v2_fill(uintptr_t region, uint32_t bytes, const uint8_t *data)
{
	for (uint32_t i = 0; i < bytes; i += 4) {
		const uint32_t value = ((uint32_t)data[i] << 24) | ((uint32_t)data[i + 1] << 16) |
		    ((uint32_t)data[i + 2] << 8) | (uint32_t)data[i + 3];

		*(volatile uint32_t *)(region + i) = value;
	}
}

static uint8_t
_v2_byte(uintptr_t region, uint32_t i)
{
	const uint32_t value = *(volatile uint32_t *)(region + (i & ~3UL));

	return (uint8_t)(value >> ((3 - (i & 3)) * 8));
}

static uint8_t
_wh_byte(const uint8_t *region, uint32_t i)
{
	return *(volatile uint8_t *)(CPU_CACHE_THROUGH | ((uintptr_t)region + i));
}

/* What a region must hold after a copy of count bytes of the pattern (count 0: guard only) */
static uint8_t
_want(uint32_t frame, uint32_t copy, uint32_t count, uint32_t i)
{
	if ((i < REGION_OFFSET) || (i >= (REGION_OFFSET + count))) {
		return GUARD;
	}

	return _pattern(frame, copy, i - REGION_OFFSET);
}

/* Checks a region byte by byte: "ok" or "bad ... at= got= want= wrong=", the first wrong byte and how many */
static void
_check_region(uint32_t frame, const char *what, uint32_t n, bool v2, uintptr_t region, uint32_t copy,
    uint32_t count)
{
	uint32_t wrong;
	wrong = 0;
	uint32_t first;
	first = 0;

	for (uint32_t i = 0; i < REGION_BYTES; i++) {
		const uint8_t got = v2 ? _v2_byte(region, i) : _wh_byte((const uint8_t *)region, i);

		if (got != _want(frame, copy, count, i)) {
			if (wrong == 0) {
				first = i;
			}

			wrong++;
		}
	}

	if (wrong == 0) {
		_print("ok ");
		_print_name(frame, what, n);
		_print("\n");

		return;
	}

	_bad++;

	const uint8_t got = v2 ? _v2_byte(region, first) : _wh_byte((const uint8_t *)region, first);

	_print("bad ");
	_print_name(frame, what, n);
	_print(" at=");
	_print_dec(first);
	_print(" got=");
	_print_hex(got, 2);
	_print(" want=");
	_print_hex(_want(frame, copy, count, first), 2);
	_print(" wrong=");
	_print_dec(wrong);
	_print("\n");
}

static void
_check(bool ok, const char *name, const char *field, uint32_t value)
{
	if (ok) {
		_print("ok ");
		_print(name);
		_print("\n");

		return;
	}

	_bad++;

	_print("bad ");
	_print(name);
	_print(" ");
	_print(field);
	_print("=");
	_print_dec(value);
	_print("\n");
}

/* Every region back to its guard bytes, and the frame's sources: the copy c into work RAM-H reads V2_SRC(c), the copy
 * c into VDP2 VRAM reads _wh_src[c] */
static void
_frame_prepare(uint32_t frame)
{
	uint8_t bytes[REGION_BYTES];

	for (uint32_t i = 0; i < REGION_BYTES; i++) {
		bytes[i] = GUARD;
	}

	for (uint32_t r = 0; r < V2_DST_REGIONS; r++) {
		_v2_fill(V2_DST(r), REGION_BYTES, bytes);
	}

	for (uint32_t r = 0; r < WH_DST_REGIONS; r++) {
		for (uint32_t i = 0; i < REGION_BYTES; i++) {
			*(volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_wh_dst[r][i]) = GUARD;
		}
	}

	for (uint32_t c = 0; c < (COUNT_COUNT + FILL_COUNT); c++) {
		for (uint32_t k = 0; k < 16; k++) {
			bytes[k] = _pattern(frame, c, k);
		}

		/* Written through the cache too: the SH-2's cache writes through, and the SCU reads memory */
		for (uint32_t k = 0; k < 16; k++) {
			_wh_src[c][k] = bytes[k];
		}

		if (c < COUNT_COUNT) {
			_v2_fill(V2_SRC(c), 16, bytes);
		}
	}
}

static bool
_queue_v2(uint32_t c, uint32_t count)
{
	return vdp_dma_xfer_enqueue((void *)(V2_DST(c) + REGION_OFFSET), _wh_src[c], count);
}

static bool
_queue_wh(uint32_t c, uint32_t count)
{
	return vdp_dma_xfer_enqueue(&_wh_dst[c][REGION_OFFSET], (const void *)V2_SRC(c), count);
}

/* Waits for the V-blank-in that runs the list: vdp2_sync_wait returns after vdp_sync.c's V-blank-in handler, which
 * runs the list and waits for its end */
static void
_frame_end(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

/* One frame of 20 copies and the 21st call; frame 1 alternates the destinations, frame 2 groups them */
static void
_frame(uint32_t frame)
{
	_frame_prepare(frame);

	/* The calls with the interrupts masked: a V-blank-in among them would run the list's first part, and the count
	 * the 21st call meets would be another */
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	uint32_t taken;
	taken = 0;

	if (frame == 1) {
		for (uint32_t c = 0; c < COUNT_COUNT; c++) {
			taken += _queue_v2(c, _counts[c]) ? 1 : 0;
			taken += _queue_wh(c, _counts[c]) ? 1 : 0;
		}
	} else {
		for (uint32_t c = 0; c < COUNT_COUNT; c++) {
			taken += _queue_v2(c, _counts[c]) ? 1 : 0;
		}

		for (uint32_t c = 0; c < COUNT_COUNT; c++) {
			taken += _queue_wh(c, _counts[c]) ? 1 : 0;
		}
	}

	for (uint32_t f = 0; f < FILL_COUNT; f++) {
		taken += _queue_v2(COUNT_COUNT + f, FILL_BYTES) ? 1 : 0;
	}

	const uint32_t count = vdp_dma_count_get();
	/* The 21st call, one into each memory: both refused */
	const bool full_v2 = _queue_v2(V2_FULL, FILL_BYTES);
	const bool full_wh = vdp_dma_xfer_enqueue(&_wh_dst[WH_FULL][REGION_OFFSET], (const void *)V2_SRC(0), FILL_BYTES);
	const uint32_t count_after = vdp_dma_count_get();

	cpu_intc_mask_set(sr_mask);

	_frame_end();

	_print("frame");
	_print_dec(frame);
	_print(" taken=");
	_print_dec(taken);
	_print(" count=");
	_print_dec(count);
	_print("\n");

	for (uint32_t c = 0; c < COUNT_COUNT; c++) {
		_check_region(frame, "v2", _counts[c], true, V2_DST(c), c, _counts[c]);
		_check_region(frame, "wh", _counts[c], false, (uintptr_t)_wh_dst[c], c, _counts[c]);
	}

	for (uint32_t f = 0; f < FILL_COUNT; f++) {
		_check_region(frame, "fill", f + 1, true, V2_DST(COUNT_COUNT + f), COUNT_COUNT + f, FILL_BYTES);
	}

	/* The list took the 20 and refused both 21st calls, which wrote nothing */
	_check((taken == LIST_ROOM) && (count == LIST_ROOM), (frame == 1) ? "frame1 room" : "frame2 room", "taken",
	    taken);
	_check(!full_v2 && !full_wh && (count_after == LIST_ROOM), (frame == 1) ? "frame1 full" : "frame2 full", "count",
	    count_after + ((full_v2 || full_wh) ? 100 : 0));
	_check_region(frame, "full v2", 21, true, V2_DST(V2_FULL), 0, 0);
	_check_region(frame, "full wh", 21, false, (uintptr_t)_wh_dst[WH_FULL], 0, 0);
}

int
main(void)
{
	/* Whatever Janus's start queued goes out first, so the list is empty here */
	_frame_end();

	_print("start " DISC_NAME "\n");

	const bool room = vdp_dma_capacity_set(LIST_ROOM);
	_check(room && (vdp_dma_capacity_get() == LIST_ROOM), "capacity", "room", vdp_dma_capacity_get());

#if defined(DMA_LIST_STRIDE_2)
	//? This control can't fail on the native until #785 lands: the native writes a 2-byte step into work RAM-H
	//? whole, where the console writes each longword at its address rounded down to 4 (dma_list.py's NATIVE_GAPS).
	vdp_dma_stride_set(SCU_DMA_STRIDE_2_BYTES);
#elif defined(DMA_LIST_STRIDE_4)
	vdp_dma_stride_set(SCU_DMA_STRIDE_4_BYTES);
#endif

	/* A count of 0 with room: refused, nothing queued, and after a frame its destination keeps its guard */
	_frame_prepare(0);
	const bool zero = vdp_dma_xfer_enqueue(&_wh_dst[WH_ZERO][REGION_OFFSET], (const void *)V2_SRC(0), 0);
	const uint32_t zero_count = vdp_dma_count_get();
	_frame_end();
	_check(!zero && (zero_count == 0), "zero", "count", zero_count + (zero ? 100 : 0));
	_check_region(0, "zero wh", 0, false, (uintptr_t)_wh_dst[WH_ZERO], 0, 0);

	_frame(1);
	_frame(2);

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp1_env_default_set();

	vdp2_tvmd_display_set();
}
