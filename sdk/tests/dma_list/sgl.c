/**
 *    Name:         sgl.c
 *    Description:  The libsgl discs of #788: slTransferEntry over Janus's frame list, against spec/sgl/system.md's
 *                  slTransferEntry: true for up to 20 calls in a frame, false for the 21st and for a count of 0, a
 *                  refused call writing nothing, the 20 copies in their destinations when slSynch returns, and SGL's
 *                  2-byte write step, libsgl's SGL exception.
 *                  sdk/tests/dma_list.py reads what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The program is system.md's control program (slInitSystem(TV_320x224, NULL, 1), 8 frames), then one frame of
 *    calls: a count of 0, ten copies, another count of 0, ten copies (counts 1 to 8 and 12 in turn, into VDP2 VRAM
 *    and into work RAM-H in turn), and a 21st copy; then slSynch, and every destination checked byte by byte with
 *    the guard bytes around it. "step" checks that libsgl gave the list SGL's 2-byte step: the native writes it into
 *    work RAM-H whole until #785 lands (dma_list.py's NATIVE_GAPS), so there the copies can't show it; on the
 *    console the copies of more than 4 bytes into work RAM-H must fail. The control, SGL_TRANSFER_CONTROL (CMakeLists.txt), gives
 *    Janus's list its own settings back after slInitSystem, room for 21 and each copy's step from its destination:
 *    "call 21" and "step" must fail, and only they.
 *
 *    The log, one line each: "start <disc>", then "ok <check>" or "bad <check> <field>=<value>...", then
 *    "end <bad lines>".
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#include <sgl.h>

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

#if defined(SGL_TRANSFER_CONTROL)
#define DISC_NAME "sgl_transfer_control"
#else
#define DISC_NAME "sgl_transfer"
#endif

/* system.md's runs: TV_320x224, no texture table, 1 V-blank a frame, 8 frames before the calls */
#define TEST_TV_320X224 0x0000
#define TEST_FRAMES     1
#define TEST_WARM_UP    8

/* The calls a frame's list takes (system.md, slTransferEntry), and the control's room */
#define LIST_ROOM    (20)
#define CONTROL_ROOM (21)

/* The counts, in turn: 1 to 8 and 12, the ones system.md measured on the console */
static const uint8_t _counts[] = { 1, 2, 3, 4, 5, 6, 7, 8, 12 };
#define COUNT_COUNT (sizeof(_counts) / sizeof(_counts[0]))

/* The copies: the 20 the list takes, the 21st, and the two counts of 0 */
#define COPIES       (LIST_ROOM + 1)
#define COPY_21      (LIST_ROOM)
#define ZERO_REGIONS (2)

/* Each destination is a region of 32 bytes: the copy at byte 8, the rest guard bytes (main.c's) */
#define REGION_BYTES  (32)
#define REGION_OFFSET (8)
#define GUARD         (0xEE)
#define SOURCE_BYTES  (16)

/* The copies into VDP2 VRAM go to bank B1 from 0x1E000, a region each (libsgl's start clears VRAM and puts its cell
 * set at banks A0's and B0's start, system.c); the sources of the copies into work RAM-H are at 0x1D000 */
#define V2_DST(i) (VDP2_VRAM_ADDR(3, 0x01E000) + ((i) * REGION_BYTES))
#define V2_SRC(i) (VDP2_VRAM_ADDR(3, 0x01D000) + ((i) * SOURCE_BYTES))

static uint8_t _wh_dst[COPIES + ZERO_REGIONS][REGION_BYTES] __aligned(16);
static uint8_t _wh_src[COPIES][SOURCE_BYTES] __aligned(16);

static uint32_t _bad;

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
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

/* Copy n goes into VDP2 VRAM when n is even, into work RAM-H when it is odd */
static bool
_into_v2(uint32_t n)
{
	return ((n & 1) == 0);
}

static uint32_t
_count(uint32_t n)
{
	return _counts[n % COUNT_COUNT];
}

/* A source byte (main.c's _pattern): the low nibble the byte's place, below 12, never the guard's E */
static uint8_t
_pattern(uint32_t n, uint32_t k)
{
	return (uint8_t)(((n & 0xF) << 4) | k);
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

static void
_v2_fill(uintptr_t region, uint32_t bytes, const uint8_t *data)
{
	for (uint32_t i = 0; i < bytes; i += 4) {
		const uint32_t value = ((uint32_t)data[i] << 24) | ((uint32_t)data[i + 1] << 16) |
		    ((uint32_t)data[i + 2] << 8) | (uint32_t)data[i + 3];

		*(volatile uint32_t *)(region + i) = value;
	}
}

/* The wrong bytes of copy n's destination region, which holds count bytes of its pattern (0: guard only) */
static uint32_t
_wrong(uint32_t n, uint32_t count, bool v2, uintptr_t region)
{
	uint32_t wrong;
	wrong = 0;

	for (uint32_t i = 0; i < REGION_BYTES; i++) {
		const uint8_t got = v2 ? _v2_byte(region, i) : _wh_byte((const uint8_t *)region, i);
		const uint8_t want = ((i < REGION_OFFSET) || (i >= (REGION_OFFSET + count))) ? GUARD :
		    _pattern(n, i - REGION_OFFSET);

		wrong += (got != want) ? 1 : 0;
	}

	return wrong;
}

static uintptr_t
_region(uint32_t n)
{
	return _into_v2(n) ? V2_DST(n) : (uintptr_t)_wh_dst[n];
}

static bool
_call(uint32_t n, uint32_t count)
{
	void * const dst = (void *)(_region(n) + REGION_OFFSET);
	void * const src = _into_v2(n) ? (void *)_wh_src[n] : (void *)V2_SRC(n);

	return slTransferEntry(src, dst, (uint16_t)count);
}

/* "ok <name>", or "bad <name> <field>=<value> wrong=<bytes>" */
static void
_check(bool ok, const char *name, uint32_t n, const char *field, uint32_t value, uint32_t wrong)
{
	if (ok) {
		_print("ok ");
		_print(name);

		if (n != 0) {
			_print(" ");
			_print_dec(n);
		}

		_print("\n");

		return;
	}

	_bad++;

	_print("bad ");
	_print(name);

	if (n != 0) {
		_print(" ");
		_print_dec(n);
	}

	_print(" ");
	_print(field);
	_print("=");
	_print_dec(value);
	_print(" wrong=");
	_print_dec(wrong);
	_print("\n");
}

static void
_prepare(void)
{
	uint8_t bytes[REGION_BYTES];

	for (uint32_t i = 0; i < REGION_BYTES; i++) {
		bytes[i] = GUARD;
	}

	for (uint32_t n = 0; n < COPIES; n++) {
		_v2_fill(V2_DST(n), REGION_BYTES, bytes);
	}

	for (uint32_t r = 0; r < (COPIES + ZERO_REGIONS); r++) {
		for (uint32_t i = 0; i < REGION_BYTES; i++) {
			*(volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_wh_dst[r][i]) = GUARD;
		}
	}

	for (uint32_t n = 0; n < COPIES; n++) {
		for (uint32_t k = 0; k < SOURCE_BYTES; k++) {
			bytes[k] = _pattern(n, k);
			_wh_src[n][k] = bytes[k];
		}

		_v2_fill(V2_SRC(n), SOURCE_BYTES, bytes);
	}
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, TEST_FRAMES);

#if defined(SGL_TRANSFER_CONTROL)
	/* The control: Janus's list with room for 21 and each copy's step from its destination, after libsgl's 20 and
	 * SGL's 2 bytes */
	(void)vdp_dma_capacity_set(CONTROL_ROOM);
	vdp_dma_stride_set(DMA_QUEUE_STRIDE_DESTINATION);
#endif

	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}

	_print("start " DISC_NAME "\n");

	_prepare();

	/* The calls with the interrupts masked: a V-blank-in among them would send the list's first part, and the 21st
	 * call would find room */
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	uint32_t taken;
	taken = 0;

	const bool zero_first = slTransferEntry((void *)V2_SRC(0), &_wh_dst[COPIES][REGION_OFFSET], 0);

	for (uint32_t n = 0; n < (LIST_ROOM / 2); n++) {
		taken += _call(n, _count(n)) ? 1 : 0;
	}

	const bool zero_middle = slTransferEntry((void *)V2_SRC(1), &_wh_dst[COPIES + 1][REGION_OFFSET], 0);

	for (uint32_t n = (LIST_ROOM / 2); n < LIST_ROOM; n++) {
		taken += _call(n, _count(n)) ? 1 : 0;
	}

	const bool call_21 = _call(COPY_21, _count(COPY_21));

	cpu_intc_mask_set(sr_mask);

	slSynch();

	_check(taken == LIST_ROOM, "calls", 0, "taken", taken, 0);

	/* libsgl's SGL exception: SGL's 2 bytes for every copy (transfer.c) */
	_check(vdp_dma_stride_get() == SCU_DMA_STRIDE_2_BYTES, "step", 0, "stride", vdp_dma_stride_get(), 0);

	/* The counts of 0: false, no room taken (the 20 after them were), their destinations untouched */
	const uint32_t zero_wrong = _wrong(0, 0, false, (uintptr_t)_wh_dst[COPIES]) +
	    _wrong(0, 0, false, (uintptr_t)_wh_dst[COPIES + 1]);
	_check(!zero_first && !zero_middle && (zero_wrong == 0), "zero", 0, "true", (zero_first ? 1 : 0) +
	    (zero_middle ? 1 : 0), zero_wrong);

	for (uint32_t n = 0; n < LIST_ROOM; n++) {
		const uint32_t wrong = _wrong(n, _count(n), _into_v2(n), _region(n));

		_check(wrong == 0, "copy", n + 1, "count", _count(n), wrong);
	}

	/* The 21st call: false, its destination untouched */
	const uint32_t wrong_21 = _wrong(COPY_21, 0, _into_v2(COPY_21), _region(COPY_21));
	_check(!call_21 && (wrong_21 == 0), "call", 21, "true", call_21 ? 1 : 0, wrong_21);

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	for (;;) {
		slSynch();
	}

	return 0;
}
