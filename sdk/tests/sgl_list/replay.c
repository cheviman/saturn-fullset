/**
 *    Name:         replay.c
 *    Description:  libsgl's VDP1 list against spec/sgl/records/list_*.txt (#18, #271): runs the cases
 *                  sgl_list.py writes, on the PC (SGL_HOST_TEST) or on the Saturn, and prints what differs and
 *                  how much was compared
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    On the PC the list goes to an array, and each frame is the two functions slSynch and the V-blank-out call.
 *    On the Saturn the cases use slInitSystem and slSynch, and the tables are read back from VDP1 VRAM once the
 *    SCU's transfer has ended. Each file of records ends with a line of its counts, which sgl_list.py
 *    compares with the ones in spec/, so a run that does less than its records have fails.
 */

#include <string.h>

#include "replay.h"
#include "sgl_internal.h"
#include "list_internal.h"

/* The records' program (system.md's m224): TV_320x224, a frame count of 1 and 8 frames before the cases. */
#define TEST_TV_320X224		0x0000
#define TEST_WIDTH		320
#define TEST_HEIGHT		224
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

#define TABLE_WORDS		16
#define TABLE_FIRST		3
#define CTRL_END		0x8000
#define WORD_COLOR		3

#define RETURNS_MAX		512
/* How many values a sweep tries before a frame: fewer than MaxPolygons and MaxVertices allow. */
#define SWEEP_FRAME		500

#ifdef SGL_HOST_TEST
#define DIFFS_MAX		1000000
#define VRAM_BYTES		0x80000
#define VRAM_START		0x25C00000UL

sgl_system_t _sgl_system;
static uint16_t _vram[VRAM_BYTES / sizeof(uint16_t)];

void
_sgl_host_write16(uint32_t address, uint16_t value)
{
	if ((address < VRAM_START) || (address >= (VRAM_START + VRAM_BYTES))) {
		printf("DIFF a write to %08X, outside VDP1 VRAM\n", (unsigned)address);
		return;
	}
	_vram[(address - VRAM_START) / sizeof(uint16_t)] = value;
}

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return _vram[table * TABLE_WORDS + word];
}
#else
#include <janus.h>

/* The serial output is slow: the first differences are enough to see what is wrong. */
#define DIFFS_MAX		40
#define DMA_LEVEL		1

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return ((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + word];
}
#endif

static struct {
	const char *file;
	const char *name;
	uint32_t frame;		/* of the case */
	uint32_t returned;
	uint8_t returns[RETURNS_MAX];
	uint32_t cases;
	uint32_t commands;
	uint32_t words;
	uint32_t ends;
	uint32_t colors;
	uint32_t values;	/* what calls returned */
	uint32_t diffs;
	uint32_t printed;
} _replay;

static bool
_diff(void)
{
	_replay.diffs++;
	_replay.printed++;

	if (_replay.printed > DIFFS_MAX) {
		return false;
	}

	printf("DIFF %s %s, frame %u: ", _replay.file, _replay.name, (unsigned)_replay.frame - 1);

	return true;
}

void
replay_file(const char *name)
{
	_replay.file = name;
	_replay.cases = _replay.commands = _replay.words = _replay.ends = 0;
	_replay.colors = _replay.values = _replay.diffs = 0;
	_replay.frame = 1;
	replay_quiet();
	_sgl_list_init(TEST_WIDTH, TEST_HEIGHT);
}

void
replay_file_end(void)
{
	printf("FILE %s cases %u commands %u words %u ends %u colors %u values %u diffs %u\n", _replay.file,
	    (unsigned)_replay.cases, (unsigned)_replay.commands, (unsigned)_replay.words, (unsigned)_replay.ends,
	    (unsigned)_replay.colors, (unsigned)_replay.values, (unsigned)_replay.diffs);
}

void
replay_case(const char *name)
{
	_replay.name = name;
	_replay.frame = 0;
	_replay.returned = 0;
	_replay.cases++;
	_sgl_matrix_unit(SGL_CURRENT_MATRIX);
}

void
replay_quiet(void)
{
	replay_frame();
	replay_frame();
}

void
replay_returned(int value)
{
	if (_replay.returned < RETURNS_MAX) {
		_replay.returns[_replay.returned] = (uint8_t)(value != 0);
	}
	_replay.returned++;
}

void
replay_frame(void)
{
#ifdef SGL_HOST_TEST
	_sgl_list_close();
	_sgl_list_upload();
#else
	slSynch();
	scu_dma_level_wait(DMA_LEVEL);
#endif
	_replay.frame++;
}

void
replay_returns(const char *expected, bool compared)
{
	if (compared) {
		/* A digit for each value, with spaces between them. */
		const uint32_t count = ((uint32_t)strlen(expected) + 1) / 2;

		if ((count != _replay.returned) && _diff()) {
			printf("%u values returned where the record has %u\n", (unsigned)_replay.returned, (unsigned)count);
		}
		for (uint32_t k = 0; (k < count) && (k < _replay.returned); k++) {
			_replay.values++;
			if ((_replay.returns[k] != (expected[k * 2] - '0')) && _diff()) {
				printf("call %u returned %u where the record has %c\n", (unsigned)k + 1, _replay.returns[k],
				    expected[k * 2]);
			}
		}
	}
	_replay.returned = 0;
}

void
replay_command(uint32_t table, const replay_command_t *expected)
{
	_replay.commands++;
	for (uint32_t k = 0; k < REPLAY_WORDS; k++) {
		if ((expected->mask & (1U << k)) == 0) {
			continue;
		}
		_replay.words++;

		const uint16_t word = _word(table, k);

		if ((word != expected->words[k]) && _diff()) {
			printf("table %u word %u is %04X where the record has %04X\n", (unsigned)table, (unsigned)k, word,
			    expected->words[k]);
		}
	}
}

void
replay_end(uint32_t table)
{
	_replay.ends++;

	const uint16_t word = _word(table, 0);

	if ((word != CTRL_END) && _diff()) {
		printf("table %u starts with %04X where the record has END\n", (unsigned)table, word);
	}
}

void
replay_colors(uint32_t count, const uint16_t *expected)
{
	for (uint32_t k = 0; k < count; k++) {
		_replay.colors++;

		const uint16_t word = _word(TABLE_FIRST + k, WORD_COLOR);

		if ((word != expected[k]) && _diff()) {
			printf("command %u is %04X's where the record has %04X's\n", (unsigned)k + 1, word, expected[k]);
		}
	}
	replay_end(TABLE_FIRST + count);
}

void
replay_value(replay_call_t call, FIXED value, int expected)
{
	_replay.values++;

	const int returned = call(value);

	if ((returned != expected) && _diff()) {
		printf("%08X returned %d where the record has %d\n", (unsigned)value, returned, expected);
	}
	if ((_replay.values % SWEEP_FRAME) == 0) {
		replay_frame();
	}
}

void
replay_sweep(replay_call_t call, FIXED first, FIXED step, uint32_t count, uint32_t runs, const FIXED (*run)[2])
{
	for (uint32_t k = 0; k < count; k++) {
		const FIXED value = (FIXED)((uint32_t)first + k * (uint32_t)step);
		int expected = 0;

		for (uint32_t r = 0; r < runs; r++) {
			expected |= (value >= run[r][0]) && (value <= run[r][1]);
		}
		replay_value(call, value, expected);
	}
}

int
main(void)
{
#ifdef SGL_HOST_TEST
	_sgl_system.textures = replay_textures;
	_sgl_system.screen_dist = (TEST_WIDTH / 2) * SGL_FIXED_ONE;
	_sgl_list_init(TEST_WIDTH, TEST_HEIGHT);
#else
	slInitSystem(TEST_TV_320X224, replay_textures, TEST_FRAMES);
	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}
#endif
	replay_cases();
	printf("done\n");
#ifdef SGL_HOST_TEST
	return 0;
#else
	while (true) {
		slSynch();
	}
#endif
}
