/**
 *    Name:         race.c
 *    Description:  Copies started from main code on each SCU DMA level while the V-blank-in uses levels 1 and 2 (#838):
 *                  the frame's list (vdp_dma_enqueue) on level 1 and VDP2's registers (vdp2_sync) on level 2, both
 *                  asked for before every copy, so every V-blank-in sets both levels up.
 *                  The race: for 600 fields a level, main code copies 64 bytes (#828's copy) with scu_dma_transfer,
 *                  its start held over a V-blank-in (race_hold.h), waits and checks every longword; then liblayer2d's
 *                  send (draw_list_work_bus.c) on level 1, libsgl's level, the same way. The hold puts every V-blank-in
 *                  where it lost the copy by chance: on the native built for round sdk01-r9 the copies started
 *                  unheld lost none in 600 fields a level, old code or new, where #828's build lost up to one a field.
 *                  The wait: on levels 1 and 2, a long copy started near the V-blank-in, so the V-blank-in finds it
 *                  running and has to wait for its end before it sets the level up; the copy and that field's frame
 *                  list copy are checked whole.
 *                  The control, dma_race_old, links scu_dma_transfer (old_scu_dma_race.c) and liblayer2d's send
 *                  (old_draw_list_work_bus.c) as they were at e5ddb5f8, started unmasked. sdk/tests/dma_list.py reads
 *                  what the disc writes to its debug port.
 *                  dma_race_free, for a console (cheviman/saturn-chevoz#290): on each level the old library's race,
 *                  held for 60 fields (the control: the copies are lost) and then not held for 1800 fields (30 s)
 *                  with copies one after another, the console's rate of lost ones; a table on the screen, no wait part.
 *    Version:      0.2.1
 *    Created:      16-12-2026
 *    Modified:     29-12-2026 (0.2.1: the draw list's table on 32 bytes, which the send asserts, #1154)
 *                  26-12-2026 (0.2.0: dma_race_free, cheviman/saturn-chevoz#290), 16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>

#include "check.h"

#include "draw_list_work_bus.h"

#if defined(DMA_RACE_OLD)
#define DISC_NAME "dma_race_old"
#else
#define DISC_NAME "dma_race"
#endif

/* The fields each level's race runs for (#828's measurement) */
#define RACE_FIELDS 600
#if defined(DMA_RACE_FREE)
/* The held control's fields and the free run's (#290): 30 s a level at 60 fields a second */
#define HELD_FIELDS 60
#define FREE_FIELDS 1800
static bool _race_free;
static uint32_t _race_total;
static uint32_t _race_lost;
static uint32_t _race_queue_lost;
#define RACE_LENGTH (_race_free ? FREE_FIELDS : HELD_FIELDS)
#define RACE_HOLD (!_race_free)
#else
#define RACE_LENGTH RACE_FIELDS
#define RACE_HOLD true
#endif
/* #828's copy: 16 longwords */
#define RACE_LONGS (16)
/* Each copy's longwords: the copy's number in the upper bits, the longword's index (under 400H) in the lower ones */
#define RACE_INDEX_BITS (10)
/* Where the race's copies go: VDP2 VRAM's bank A1, which this program doesn't show, 100H bytes a level */
#define RACE_DST(level) VDP2_VRAM_ADDR(1, (level) * 0x100)
/* The frame list's copy: bank B0 */
#define QUEUE_DST VDP2_VRAM_ADDR(2, 0x00000)
#define QUEUE_LONGS (4)
/* libsgl's level for its frame list (libsgl's list.c, SGL_DMA_LEVEL) */
#define DRAW_LIST_LEVEL (1)
/* An indirect table starts on the boundary of its size's power of two (Sega's bulletin on the SCU, No. 25): one
 * transfer of 12 bytes, 32 */
#define DRAW_LIST_TABLE_ALIGN (32)

/* The wait's copy: one indirect table of 16 transfers of 800H bytes, 32 KB into bank A1, started at line WAIT_LINE of
 * the 240 the program shows, 4 lines before the V-blank-in. On the native 16 KB took 5 lines from line 100 (sdk01-r10,
 * 16-12-2026), so the copy runs about 6 lines into the V blank. Each transfer is within the 1000H bytes a level 1 or
 * 2 transfer moves (Sega Saturn Technical Bulletin #39) */
#define WAIT_FIELDS (60)
#define WAIT_XFERS (16)
#define WAIT_XFER_BYTES (0x800)
#define WAIT_XFER_LONGS (WAIT_XFER_BYTES / sizeof(uint32_t))
#define WAIT_DST VDP2_VRAM_ADDR(1, 0x00000)
#define WAIT_LINE (236)
/* The table's boundary: 16 transfers of 12 bytes, 192, the power of two above */
#define WAIT_TABLE_ALIGN (256)

static uint32_t _src[WAIT_XFER_LONGS] __aligned(16);
static uint32_t _queued[QUEUE_LONGS] __aligned(16);
static draw_list_transfer_t _draw_list_table __aligned(DRAW_LIST_TABLE_ALIGN);
static scu_dma_xfer_t _wait_table[WAIT_XFERS] __aligned(WAIT_TABLE_ALIGN);

static volatile uint32_t _fields;
/* The level main code copies on, and the fields whose V-blank-in found it busy in DSTA */
static volatile scu_dma_level_t _race_level;
static volatile uint32_t _met;

volatile bool race_hold_once;

void
race_hold(void)
{
	if (!race_hold_once) {
		return;
	}

	race_hold_once = false;

	vdp2_tvmd_vblank_out_wait();
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

/* The program's V-blank-in callback runs before the handler sends the frame's list and commits VDP2's registers
 * (vdp_sync.c, _vblank_in_handler): a level busy here is main code's copy, still running */
static void
_vblank_in(void *work __unused)
{
	_fields++;

	if (scu_dma_level_busy(_race_level) != 0) {
		_met++;
	}
}

/* The frame list's copy's number: never the same twice in the program, so a copy that didn't come shows
 * (_queue_arrived) */
static uint32_t _queue_number;

/* The frame's list and VDP2's registers, asked for again: the next V-blank-in sets levels 1 and 2 up */
static void
_vblank_work(void)
{
	_queue_number++;

	for (uint32_t i = 0; i < QUEUE_LONGS; i++) {
		_queued[i] = _queue_number;
	}

	(void)vdp_dma_enqueue((void *)QUEUE_DST, _queued, sizeof(_queued));
	vdp2_sync();
}

/* The frame list's copy since the last V-blank-in: another number than before, all four longwords alike */
static bool
_queue_arrived(uint32_t *queued)
{
	volatile uint32_t * const queue_dst = (volatile uint32_t *)QUEUE_DST;
	const uint32_t now = queue_dst[0];
	bool whole = (now != *queued);

	for (uint32_t i = 1; i < QUEUE_LONGS; i++) {
		whole = whole && (queue_dst[i] == now);
	}

	*queued = now;

	return whole;
}

static void
_send_direct(scu_dma_level_t level, void *dst)
{
	scu_dma_transfer(level, dst, _src, RACE_LONGS * sizeof(uint32_t));
	scu_dma_transfer_wait(level);
}

static void
_send_draw_list(scu_dma_level_t level, void *dst)
{
	/* The send marks the table's end in its source each time */
	_draw_list_table.bytes = RACE_LONGS * sizeof(uint32_t);
	_draw_list_table.destination = (uint32_t)dst;
	_draw_list_table.source = (uint32_t)_src;

	_draw_list_work_bus_send(&_draw_list_table, 1, (uint8_t)level);
	_draw_list_work_bus_wait((uint8_t)level);
}

/* One race: name's copies on level through send; queue_name, the frame list's copies meanwhile */
typedef struct race {
	const char *name;
	const char *queue_name;
	scu_dma_level_t level;
	void (*send)(scu_dma_level_t level, void *dst);
} race_t;

static void
_race(const race_t *race)
{
	volatile uint32_t * const dst = (volatile uint32_t *)RACE_DST(race->level);
	uint32_t total = 0;
	uint32_t lost = 0;
	uint32_t queue_lost = 0;
	uint32_t queued = ((volatile uint32_t *)QUEUE_DST)[0];

	const uint32_t first = _fields;

	while ((_fields - first) < RACE_LENGTH) {
		total++;

		for (uint32_t i = 0; i < RACE_LONGS; i++) {
			_src[i] = (total << RACE_INDEX_BITS) | i;
		}

		_vblank_work();

		const uint32_t field = _fields;

		race_hold_once = RACE_HOLD;
		race->send(race->level, (void *)dst);

		for (uint32_t i = 0; i < RACE_LONGS; i++) {
			if (dst[i] != ((total << RACE_INDEX_BITS) | i)) {
				lost++;
				break;
			}
		}

		/* The hold waits past a V-blank-in, so one came since; with the mask it is taken after the start */
#if defined(DMA_RACE_FREE)
		/* Unheld, copies go back to back until the field's V-blank-in has come, so its moment falls anywhere in
		 * them */
		while (_race_free && (_fields == field)) {
			total++;

			for (uint32_t i = 0; i < RACE_LONGS; i++) {
				_src[i] = (total << RACE_INDEX_BITS) | i;
			}

			race->send(race->level, (void *)dst);

			for (uint32_t i = 0; i < RACE_LONGS; i++) {
				if (dst[i] != ((total << RACE_INDEX_BITS) | i)) {
					lost++;
					break;
				}
			}
		}
#endif
		while (_fields == field) {
		}

		if (!_queue_arrived(&queued)) {
			queue_lost++;
		}
	}

#if defined(DMA_RACE_FREE)
	_race_total = total;
	_race_lost = lost;
	_race_queue_lost = queue_lost;
#endif

	_print("info ");
	_print(race->name);
	_print(" copies ");
	_print_dec(total);
	_print(" lost ");
	_print_dec(lost);
	_print(" queue_lost ");
	_print_dec(queue_lost);
	_print("\n");

	_check(lost == 0, race->name, "lost", lost);
	/* The frame's list, on level 1 every field */
	_check(queue_lost == 0, race->queue_name, "lost", queue_lost);
}

/* A long copy on level running when the V-blank-in comes: the V-blank-in waits for it (scu_dma_config_set), so the
 * copy and the frame list's copy both arrive whole */
static void
_wait(scu_dma_level_t level, const char *met_name, const char *name, const char *queue_name)
{
	volatile uint32_t * const dst = (volatile uint32_t *)WAIT_DST;
	uint32_t total = 0;
	uint32_t lost = 0;
	uint32_t queue_lost = 0;
	uint32_t queued = ((volatile uint32_t *)QUEUE_DST)[0];

	for (uint32_t k = 0; k < WAIT_XFERS; k++) {
		_wait_table[k].len = WAIT_XFER_BYTES;
		_wait_table[k].dst = WAIT_DST + (k * WAIT_XFER_BYTES);
		_wait_table[k].src = (uint32_t)_src;
	}

	_wait_table[WAIT_XFERS - 1].src |= SCU_DMA_INDIRECT_TABLE_END;

	const scu_dma_level_cfg_t cfg = {
		.mode = SCU_DMA_MODE_INDIRECT,
		.xfer.indirect = _wait_table,
		.space = SCU_DMA_SPACE_BUS_B,
		.stride = SCU_DMA_STRIDE_2_BYTES,
		.update = SCU_DMA_UPDATE_NONE
	};
	scu_dma_handle_t handle = { 0 };

	scu_dma_config_buffer(&handle, &cfg);

	_race_level = level;
	_met = 0;

	for (uint32_t f = 0; f < WAIT_FIELDS; f++) {
		total++;

		for (uint32_t i = 0; i < WAIT_XFER_LONGS; i++) {
			_src[i] = (total << RACE_INDEX_BITS) | i;
		}

		_vblank_work();

		vdp2_tvmd_vblank_out_wait();

		/* Latched before each read (ST-058-R2, EXTEN's EXLTEN); at or past the line, as a poll can miss it exactly */
		do {
			vdp2_tvmd_extern_latch();
		} while (vdp2_tvmd_vcount_get() < WAIT_LINE);

		const uint32_t field = _fields;

		scu_dma_config_start(level, &handle, NULL, NULL);
		scu_dma_level_wait(level);

		while (_fields == field) {
		}

		for (uint32_t k = 0; k < WAIT_XFERS; k++) {
			bool whole = true;

			for (uint32_t i = 0; i < WAIT_XFER_LONGS; i++) {
				whole = whole && (dst[(k * WAIT_XFER_LONGS) + i] == ((total << RACE_INDEX_BITS) | i));
			}

			if (!whole) {
				lost++;
				break;
			}
		}

		if (!_queue_arrived(&queued)) {
			queue_lost++;
		}
	}

	_race_level = 0;

	_print("info ");
	_print(name);
	_print(" copies ");
	_print_dec(total);
	_print(" met ");
	_print_dec(_met);
	_print(" lost ");
	_print_dec(lost);
	_print(" queue_lost ");
	_print_dec(queue_lost);
	_print("\n");

	/* The V-blank-in found the copy running at least once, or this part shows nothing */
	_check(_met != 0, met_name, "met", _met);
	_check(lost == 0, name, "lost", lost);
	_check(queue_lost == 0, queue_name, "lost", queue_lost);
}

/* Levels 0 to 2 through scu_dma_transfer, then liblayer2d's send on libsgl's level */
static const race_t _races[] = {
	{ "race level 0", "race level 0 queue", 0, _send_direct },
	{ "race level 1", "race level 1 queue", 1, _send_direct },
	{ "race level 2", "race level 2 queue", 2, _send_direct },
	{ "draw_list level 1", "draw_list level 1 queue", DRAW_LIST_LEVEL, _send_draw_list }
};

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	/* Whatever Janus's start queued goes out first */
	vdp2_sync();
	vdp2_sync_wait();

	_print("start " DISC_NAME "\n");
	_print("info main fields ");
	_print_dec(_fields);
	_print("\n");

#if defined(DMA_RACE_FREE)
	static const char * const names[] = { "lvl0", "lvl1", "lvl2", "list1" };
	static uint32_t results[4][2][3];

	for (uint32_t k = 0; k < (sizeof(_races) / sizeof(_races[0])); k++) {
		for (uint32_t f = 0; f < 2; f++) {
			_race_free = (f != 0);
			_race(&_races[k]);
			results[k][f][0] = _race_total;
			results[k][f][1] = _race_lost;
			results[k][f][2] = _race_queue_lost;
		}
	}

	/* dbgio starts only now, so its own copies can't meet the race's */
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1Hdma_race_free 0.2.0 (#290)\n");
	dbgio_printf("level run  copies    lost  list lost\n");

	for (uint32_t k = 0; k < 4; k++) {
		for (uint32_t f = 0; f < 2; f++) {
			dbgio_printf("%-5s %s %7lu %7lu %5lu\n", names[k], (f != 0) ? "free" : "held",
			    (unsigned long)results[k][f][0], (unsigned long)results[k][f][1],
			    (unsigned long)results[k][f][2]);
			printf("dma_race_free: %s %s %lu %lu %lu\n", names[k], (f != 0) ? "free" : "held",
			    (unsigned long)results[k][f][0], (unsigned long)results[k][f][1],
			    (unsigned long)results[k][f][2]);
		}
	}

	dbgio_printf("control: held must lose copies");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
#endif

	_wait(1, "wait level 1 met", "wait level 1", "wait level 1 queue");
	_wait(2, "wait level 2 met", "wait level 2", "wait level 2 queue");

	for (uint32_t k = 0; k < (sizeof(_races) / sizeof(_races[0])); k++) {
		_race(&_races[k]);
	}

	/* The fields the checks took, for dma_list.py's frame count (FRAMES_OF) */
	_print("info fields ");
	_print_dec(_fields);
	_print("\n");

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}
