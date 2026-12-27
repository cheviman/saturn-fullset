/**
 *    Name:         main.c
 *    Description:  A feed's samples written by the CPU and by the SCU's DMA (#1070). Each case plays the same sound, a
 *                  piece at a time, reads the ring back from sound RAM and leaves its hash, how many samples the DMA wrote
 *                  and, for the timed ones, what the master had left of each field with the field's VDP1 and VDP2 uploads
 *                  going on. sdk/tests/feed_dma.py works out what each must be. On a console, where nothing reads the
 *                  record, the page at the end is what there is to see: each case's blocks against the sound's.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *                  27-12-2026 (0.2.0: the page at the end)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <string.h>

#include "feed_dma_test.h"

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, FD_RECORD_OFFSET))
// Free VRAM for the program's own transfer on level 0, and for the field's upload.
#define VRAM_BUSY		VDP2_VRAM_ADDR(0, 0x00000)
#define VRAM_FIELD		VDP2_VRAM_ADDR(2, 0x00000)
#define BACK_SCREEN_ADDR	(0x25E00000UL + FD_BACK_SCREEN_OFFSET)

#define SOUND_RAM_BASE		0x25A00000UL
#define BLOCK			SCSP_SOUND_RING_BLOCK
#define BLOCK_WORDS		(BLOCK / 2)
#define RING_SAMPLES		(FD_BLOCKS * BLOCK)
#define SLOT			0
#define LEVEL			0x20
// Fields to wait for the driver before a case fails.
#define WAIT_FIELDS		120
#define BUSY_BYTES		0x10000

#define CHECK(good)		_check((good), __LINE__)

typedef struct {
	uint8_t channels;
	bool dma;
	uint16_t piece;
	uint8_t how;
} case_t;

static const case_t _cases[] = {
	{ 2, false, FD_PIECE, FD_HOW_PLAIN },
	{ 2, true, FD_PIECE, FD_HOW_PLAIN },
	{ 1, true, FD_PIECE, FD_HOW_PLAIN },
	// An odd piece: the runs begin and end on odd words.
	{ 2, true, FD_PIECE - 1, FD_HOW_PLAIN },
	// The ring in one write: more transfers than the table has.
	{ 2, true, FD_SOURCE, FD_HOW_PLAIN },
	// Pieces too small for it.
	{ 2, true, 40, FD_HOW_PLAIN },
	{ 2, true, FD_PIECE, FD_HOW_BUSY },
	{ 2, true, FD_PIECE, FD_HOW_HANDLER },
	{ 2, true, FD_PIECE, FD_HOW_LWRAM },
	{ 2, true, FD_PIECE, FD_HOW_RIGHT_ODD },
	{ 2, true, FD_PIECE, FD_HOW_ODD },
	{ 2, true, FD_SOURCE, FD_HOW_STOP },
	{ 2, false, FD_PIECE, FD_HOW_NONE },
	{ 1, false, FD_PIECE, FD_HOW_TIMED },
	{ 1, true, FD_PIECE, FD_HOW_TIMED },
	{ 2, false, FD_PIECE, FD_HOW_TIMED },
	{ 2, true, FD_PIECE, FD_HOW_TIMED },
	{ 2, true, FD_PIECE, FD_HOW_TIMED_AFTER }
};
#define CASES			(sizeof(_cases) / sizeof(_cases[0]))

_Static_assert(CASES <= FD_CASES_MAX, "the record holds the cases");

// A sample more than the sound: its first again, for the channels that begin on an odd word.
static int16_t _source[2][FD_SOURCE + 2] __aligned(4);
static int16_t _source_lwram[2][FD_SOURCE + 2] __aligned(4) __attribute__((section(".lwram.bss.feed_dma")));
static vdp1_cmdt_t _cmdts[FD_VDP1_TABLES] __aligned(32);
static uint8_t _upload[FD_VDP2_BYTES] __aligned(4);

static scsp_sound_feed_t _feed;
static const case_t *_case;
static volatile uint32_t *_words;
static const int16_t *_from[2];
// The handler's case changes it from the V-blank-out.
static volatile uint32_t _written;
static uint32_t _seen;
static uint32_t _seen_place;
static cpu_perf_t _write_time;
static volatile uint32_t _fields;
static volatile uint32_t _handler_count;

static void
_check(bool good, uint32_t line)
{
	if (!good && _words[FD_C_FAILED] == 0) {
		_words[FD_C_FAILED] = line;
	}
}

static uint32_t
_part(uint32_t channel)
{
	return SOUND_RAM_BASE + _feed.address + channel * SCSP_SOUND_FEED_PART_SIZE((uint32_t)FD_BLOCKS) + SCSP_SOUND_FEED_RING;
}

// The blocks finished since the last look, as sound RAM has them.
static void
_blocks_look(void)
{
	scsp_sound_feed_dma_wait();
	while ((int16_t)(_feed.block - (uint16_t)_seen) > 0) {
		if (_feed.playing && (int16_t)(scsp_sound_feed_entered_get(&_feed) - (uint16_t)_seen) > 0) {
			// The driver may have cleared it.
			_words[FD_C_MISSED]++;
		}
		for (uint32_t c = 0; c < _case->channels; c++) {
			const volatile uint32_t *word = (volatile uint32_t *)(_part(c) + _seen_place * BLOCK * sizeof(int16_t));
			uint32_t hash = _words[FD_C_HASH + c];

			for (uint32_t i = 0; i < BLOCK_WORDS; i++) {
				hash = (hash ^ *word++) * FD_FNV_PRIME;
			}
			_words[FD_C_HASH + c] = hash;
		}
		_seen++;
		_seen_place = (_seen_place + 1) % FD_BLOCKS;
	}
	_words[FD_C_SEEN] = _seen;
}

static uint32_t
_write(uint32_t count)
{
	const uint32_t at = _written % FD_SOURCE;
	const int16_t * const samples[2] = { &_from[0][at], &_from[1][at] };

	if (count > FD_SOURCE - at) {
		count = FD_SOURCE - at;
	}

	const uint32_t written = scsp_sound_feed_write(&_feed, samples, count);

	_written += written;
	return written;
}

static void
_vblank_out(void *work __unused)
{
	_fields++;
	if (_handler_count != 0) {
		(void)_write(_handler_count);
		_handler_count = 0;
	}
}

static void
_field(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_open(void)
{
	uint32_t fields = 0;

	_written = 0;
	_seen = 0;
	_seen_place = 0;
	CHECK(scsp_sound_feed_open(&_feed, SLOT, _case->channels) == SCSP_SOUND_OK);
	while (scsp_sound_feed_room_get(&_feed) < RING_SAMPLES && fields < WAIT_FIELDS) {
		_field();
		fields++;
	}
	CHECK(fields < WAIT_FIELDS);
}

// The whole ring, a piece at a time, and nothing played.
static void
_ring_fill(void)
{
	while (_written < RING_SAMPLES) {
		const uint32_t before = _written;
		const uint32_t left = RING_SAMPLES - _written;
		const uint32_t count = (_case->piece < left) ? _case->piece : left;

		// The program's buffer would be filled again here.
		scsp_sound_feed_dma_wait();
		switch (_case->how) {
		case FD_HOW_BUSY:
			scu_dma_transfer(0, (void *)VRAM_BUSY, _source, BUSY_BYTES);
			(void)_write(count);
			scu_dma_level_wait(0);
			break;
		case FD_HOW_HANDLER:
			_handler_count = count;
			while (_handler_count != 0) {
			}
			break;
		default:
			(void)_write(count);
			break;
		}
		if (_written == before) {
			CHECK(false);
			return;
		}
	}
	_blocks_look();
}

// A stop with the DMA running, and a key on: the first waits for it, the second says it isn't ready.
static void
_stopped(void)
{
	const scsp_sound_play_t play = { .oct = 0, .fns = 0, .level = LEVEL, .pan = SCSP_SOUND_FEED_PAN_LEFT };

	(void)_write(RING_SAMPLES);
	CHECK(scsp_sound_feed_dma_busy_get());
	CHECK(scsp_sound_feed_start(&_feed, &play) == SCSP_SOUND_ERROR_NOT_READY);
	CHECK(scsp_sound_feed_dma_busy_get());
	CHECK(scsp_sound_feed_stop(&_feed) == SCSP_SOUND_OK);
	CHECK(!scsp_sound_feed_dma_busy_get());
	_words[FD_C_DMA_SAMPLES] = _feed.dma_samples;
}

static void
_uploads(void)
{
	vdp1_sync_cmdt_put(_cmdts, FD_VDP1_TABLES, 0);
	CHECK(vdp_dma_enqueue((void *)VRAM_FIELD, _upload, FD_VDP2_BYTES));
}

static void
_timed_write(void)
{
	if (_case->how == FD_HOW_NONE) {
		return;
	}
	cpu_perf_start(&_write_time);
	(void)_write(_case->piece);
	cpu_perf_stop(&_write_time);
}

// What the master has left of the field: a round of this loop is always the same instructions, in the cache.
static uint32_t __noinline
_idle(void)
{
	const uint32_t now = _fields;
	uint32_t rounds = 0;

	while (_fields == now) {
		rounds++;
	}
	return rounds;
}

static void
_timed(void)
{
	const scsp_sound_play_t play = { .oct = 0, .fns = 0, .level = LEVEL, .pan = SCSP_SOUND_FEED_PAN_LEFT };
	const bool feeds = (_case->how != FD_HOW_NONE);
	uint32_t rounds = 0;

	if (feeds) {
		for (uint32_t i = 0; i < FD_AHEAD_PIECES; i++) {
			scsp_sound_feed_dma_wait();
			(void)_write(_case->piece);
		}
		scsp_sound_feed_dma_wait();
		CHECK(scsp_sound_feed_start(&_feed, &play) == SCSP_SOUND_OK);
	}
	cpu_perf_clear(&_write_time);
	_field();

	for (uint32_t i = 0; i < FD_FIELDS; i++) {
		if (_case->how == FD_HOW_TIMED_AFTER) {
			_uploads();
			_timed_write();
		} else {
			_timed_write();
			_uploads();
		}
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
		if ((i & 1) == 0 && feeds) {
			_blocks_look();
		}

		const uint32_t field = _idle();

		if ((i & 1) != 0) {
			rounds += field;
		}
		vdp1_sync_wait();
		vdp2_sync_wait();
	}
	_words[FD_C_FIELDS] = FD_FIELDS / 2;
	_words[FD_C_ROUNDS] = rounds;
	_words[FD_C_WRITE_US] = cpu_perf_us_get(&_write_time);
	_words[FD_C_UNDERRUNS] = _feed.underruns;
}

static void
_case_run(void)
{
	const int16_t (* const source)[FD_SOURCE + 2] = (_case->how == FD_HOW_LWRAM) ? _source_lwram : _source;

	_from[0] = &source[0][(_case->how == FD_HOW_ODD) ? 1 : 0];
	_from[1] = &source[1][(_case->how == FD_HOW_ODD || _case->how == FD_HOW_RIGHT_ODD) ? 1 : 0];
	_words[FD_C_CHANNELS] = _case->channels;
	_words[FD_C_DMA] = _case->dma;
	_words[FD_C_PIECE] = _case->piece;
	_words[FD_C_HOW] = _case->how;
	_words[FD_C_HASH] = FD_FNV_OFFSET;
	_words[FD_C_HASH + 1] = FD_FNV_OFFSET;

	scsp_sound_feed_dma_set(&_feed, _case->dma);
	_open();
	if (_case->how == FD_HOW_STOP) {
		_stopped();
		return;
	}
	if (_case->how >= FD_HOW_NONE) {
		_timed();
	} else {
		_ring_fill();
	}
	_words[FD_C_DMA_SAMPLES] = _feed.dma_samples;
	for (uint32_t c = 0; c < _case->channels; c++) {
		_words[FD_C_LEA + c] = *(volatile uint16_t *)(_part(c) + SCSP_SOUND_FEED_LEA((uint32_t)FD_BLOCKS) * sizeof(int16_t));
	}
	CHECK(scsp_sound_feed_stop(&_feed) == SCSP_SOUND_OK);
}

static void
_sound_make(void)
{
	static const uint32_t seeds[2] = { FD_SEED_LEFT, FD_SEED_RIGHT };

	for (uint32_t c = 0; c < 2; c++) {
		uint32_t x = seeds[c];

		for (uint32_t i = 0; i < FD_SOURCE; i++) {
			x = x * FD_LCG_MUL + FD_LCG_ADD;
			_source[c][i] = (int16_t)(x >> 16);
		}
		_source[c][FD_SOURCE] = _source[c][0];
	}
	(void)memcpy(_source_lwram, _source, sizeof(_source));
}

static void
_list_make(void)
{
	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(319, 223),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(319, 223),
		.local = INT16_VEC2_INITIALIZER(0, 0)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	vdp1_env_preamble_populate(&_cmdts[0], &coords);
	for (uint32_t i = 3; i < FD_VDP1_TABLES - 1; i++) {
		const int16_t x = (int16_t)(i & 0x3F);
		const int16_vec2_t points[] = {
			INT16_VEC2_INITIALIZER(x, 0), INT16_VEC2_INITIALIZER(x + 3, 0),
			INT16_VEC2_INITIALIZER(x + 3, 3), INT16_VEC2_INITIALIZER(x, 3)
		};

		vdp1_cmdt_polygon_set(&_cmdts[i]);
		vdp1_cmdt_draw_mode_set(&_cmdts[i], draw_mode);
		vdp1_cmdt_color_set(&_cmdts[i], RGB1555(1, 31, 0, 8));
		vdp1_cmdt_vtx_set(&_cmdts[i], points);
	}
	vdp1_cmdt_end_set(&_cmdts[FD_VDP1_TABLES - 1]);
}

// Whether what the case read back from sound RAM is the sound: its blocks' hash, and the sample at LEA. A stop reads none.
static bool
_case_right(const volatile uint32_t *words)
{
	const uint32_t how = words[FD_C_HOW];
	const uint32_t longs = words[FD_C_SEEN] * BLOCK_WORDS;

	if (words[FD_C_FAILED] != 0 || words[FD_C_MISSED] != 0 || words[FD_C_UNDERRUNS] != 0) {
		return false;
	}
	if (how == FD_HOW_NONE || how == FD_HOW_STOP) {
		return true;
	}
	if (longs == 0) {
		return false;
	}
	for (uint32_t c = 0; c < words[FD_C_CHANNELS]; c++) {
		const uint32_t shift = (how == FD_HOW_ODD || (how == FD_HOW_RIGHT_ODD && c == 1)) ? 1 : 0;
		uint32_t hash = FD_FNV_OFFSET;

		for (uint32_t i = 0; i < longs; i++) {
			const uint32_t at = (i * 2) % FD_SOURCE + shift;
			const uint32_t value = ((uint32_t)(uint16_t)_source[c][at] << 16) | (uint16_t)_source[c][at + 1];

			hash = (hash ^ value) * FD_FNV_PRIME;
		}
		if (hash != words[FD_C_HASH + c] || words[FD_C_LEA + c] != (uint16_t)_source[c][shift]) {
			return false;
		}
	}
	return true;
}

// After the last case, so that no measurement has the text's writes in it.
static void
_page(void)
{
	static const char * const hows[] = {
		"plain", "busy", "handlr", "lwram", "rodd", "odd", "stop", "none", "timed", "after"
	};
	uint32_t wrong = 0;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_field();

	dbgio_printf("\x1b[2J\x1b[1;1Hfeed_dma 0.2.0 (#1070)  bare field %lu\n\n", (unsigned long)RECORD[FD_W_BARE]);
	dbgio_printf("ch by  piece how        dma s idle   us\n");
	for (uint32_t i = 0; i < CASES; i++) {
		const volatile uint32_t * const words = &RECORD[FD_W_CASE + i * FD_CASE_WORDS];
		const uint32_t fields = words[FD_C_FIELDS];
		const bool right = _case_right(words);

		wrong += right ? 0 : 1;
		dbgio_printf("%lu %s %5lu %-6s %s %6lu", (unsigned long)words[FD_C_CHANNELS], (words[FD_C_DMA] != 0) ? "dma" : "cpu",
			(unsigned long)words[FD_C_PIECE], hows[words[FD_C_HOW]], right ? "ok" : "NO",
			(unsigned long)words[FD_C_DMA_SAMPLES]);
		if (fields != 0) {
			// The rounds of the idle loop left in a field, and the microseconds of a write.
			dbgio_printf(" %5lu %4lu", (unsigned long)(words[FD_C_ROUNDS] / fields),
				(unsigned long)(words[FD_C_WRITE_US] / FD_FIELDS));
		}
		if (words[FD_C_FAILED] != 0) {
			dbgio_printf(" l.%lu", (unsigned long)words[FD_C_FAILED]);
		}
		dbgio_printf("\n");
	}
	dbgio_printf("\nwrong %lu of %lu  complete!", (unsigned long)wrong, (unsigned long)CASES);
	dbgio_flush();
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, (rgb1555_t){ .raw = (wrong == 0) ? FD_BACK_RIGHT : FD_BACK_WRONG });
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, RGB1555(1, 0, 16, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	volatile uint32_t * const record = RECORD;

	cpu_perf_init();
	scsp_sound_init();
	vdp_sync_vblank_out_set(_vblank_out, NULL);
	for (uint32_t i = 0; i < FD_W_CASE + FD_CASES_MAX * FD_CASE_WORDS; i++) {
		record[i] = 0;
	}
	record[FD_W_MAGIC] = FD_MAGIC;
	_sound_make();
	_list_make();
	_words = &record[FD_W_CASE];
	CHECK(scsp_sound_feed_alloc(&_feed, 2, FD_BLOCKS) == SCSP_SOUND_OK);
	_field();
	(void)_idle();
	record[FD_W_BARE] = _idle();
	for (uint32_t i = 0; i < CASES; i++) {
		_case = &_cases[i];
		_words = &record[FD_W_CASE + i * FD_CASE_WORDS];
		_case_run();
		record[FD_W_CASES] = i + 1;
	}
	record[FD_W_DONE] = FD_DONE;
	_page();
	while (true) {
		_field();
	}
}
