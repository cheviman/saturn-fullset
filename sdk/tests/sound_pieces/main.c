/**
 *    Name:         main.c
 *    Description:  Samples loaded into sound RAM by pieces (#1020): four samples, 16 and 8 bits, longer than a slot
 *                  reaches and shorter, all of odd length, written by pieces out of order, and a fifth written a block
 *                  at a time while it plays. The calls that must be refused are made too. What the calls return goes
 *                  out on the master's SCI, and sound RAM and the sound are sdk/tests/sound_pieces.py's to check.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    SOUND_PIECES_WHOLE loads each sample in one call instead. SOUND_PIECES_SHIFTED, the control, writes one piece of
 *    each a sample before its place, and the fifth's blocks after the driver has read them.
 *
 *    The lines on the SCI, numbers decimal: "early <calls refused before scsp_sound_init> <of>", "sample <number>
 *    <error> <address> <ring>", "refused <calls> <of>", "free <bytes that the refused calls took>", "writes <errors>",
 *    "plays <errors>", "done".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// The samples: number, length and bits. sound_pieces.py has the same numbers.
#define SAMPLES		5U
#define LONG_SAMPLES	70001U
#define SHORT_SAMPLES	5001U
#define STREAM_SAMPLES	70000U
#define STREAM		4U

#if (LONG_SAMPLES <= SCSP_SOUND_SAMPLES_MAX) || (STREAM_SAMPLES <= SCSP_SOUND_SAMPLES_MAX)
#error "the long samples must be longer than SCSP_SOUND_SAMPLES_MAX"
#endif

static const struct {
	uint32_t length;
	bool pcm8b;
} _made[SAMPLES] = {
	{ LONG_SAMPLES, false }, { LONG_SAMPLES, true }, { SHORT_SAMPLES, false }, { SHORT_SAMPLES, true },
	{ STREAM_SAMPLES, false }
};

// The LCG of sound_stream_analysis.py's lcg_samples, and a sample's seed: SEED and its number.
#define LCG_MUL		1103515245U
#define LCG_ADD		12345U
#define SEED		0x10200000U

// The pieces' lengths, over and over to the sample's end: odd ones, so an 8-bit piece begins and ends inside a word.
static const uint32_t _pieces[] = { 1, 4095, 24577, 2, 333, 12288 };
#define PIECES		(sizeof(_pieces) / sizeof(_pieces[0]))
// The control's piece out of place, the fifth sample's apart: the short samples have three.
#define SHIFTED_PIECE	2U

// What the free sound RAM holds before the loads, so that what a load leaves unwritten shows.
#define FILL		0xA5A5U
#define SOUND_RAM_WORDS	((volatile uint16_t *)0x25A00000UL)

// The plays, 0.75 of the samples' own rate (ST-077-R2 p. 73: 2^OCT * (1024 + FNS) / 1024): not 1, where a slot has no
// fraction to interpolate at. A field is 735 outputs, so a block of 4,096 samples plays in 7.4 fields.
#define OCT		(-1)
#define FNS		512
#define BLOCK_FIELDS	7U
// The fields between two plays: the first past the last one's end, the second for the sound to end in silence.
#define LONG_FIELDS	140U
#define SHORT_FIELDS	24U

static union {
	uint16_t words[LONG_SAMPLES];
	uint8_t bytes[LONG_SAMPLES];
} _data;

static scsp_sound_sample_t _samples[SAMPLES];
static uint32_t _write_errors;
static uint32_t _refused;
static uint32_t _refusals;

static void
_line(const char *name, uint32_t a, uint32_t b)
{
	printf("%s %lu %lu\n", name, (unsigned long)a, (unsigned long)b);
}

static void
_generate(uint32_t number)
{
	uint32_t x = SEED + number;

	for (uint32_t i = 0; i < _made[number].length; i++) {
		x = (x * LCG_MUL) + LCG_ADD;
		if (_made[number].pcm8b) {
			_data.bytes[i] = (uint8_t)(x >> 24);
		} else {
			_data.words[i] = (uint16_t)(x >> 16);
		}
	}
}

static const void *
_data_at(uint32_t number, uint32_t offset)
{
	return _made[number].pcm8b ? (const void *)&_data.bytes[offset] : (const void *)&_data.words[offset];
}

static void
_write(uint32_t number, uint32_t offset, uint32_t from, uint32_t length)
{
	if (scsp_sound_sample_write(&_samples[number], offset, _data_at(number, from), length) != SCSP_SOUND_OK) {
		_write_errors++;
	}
}

// The odd pieces first and the even ones between them after: a piece finds its neighbours there, or not yet.
static void __unused
_pieces_write(uint32_t number)
{
	const uint32_t length = _made[number].length;

	for (uint32_t turn = 0; turn < 2; turn++) {
		uint32_t at = 0;

		for (uint32_t piece = 0; at < length; piece++) {
			const uint32_t left = length - at;
			const uint32_t size = (_pieces[piece % PIECES] < left) ? _pieces[piece % PIECES] : left;

			if ((piece % 2) != turn) {
				uint32_t to = at;

#ifdef SOUND_PIECES_SHIFTED
				if (piece == SHIFTED_PIECE) {
					to--;
				}
#endif
				_write(number, to, at, size);
			}
			at += size;
		}
	}
}

static void
_load(uint32_t number)
{
	const uint32_t length = _made[number].length;
	const bool pcm8b = _made[number].pcm8b;

	_generate(number);

#ifdef SOUND_PIECES_WHOLE
	const int32_t error = scsp_sound_sample_load(&_samples[number], _data_at(number, 0), length, pcm8b);
#else
	const int32_t error = scsp_sound_sample_take(&_samples[number], length, pcm8b);

	// The fifth's blocks are written while it plays.
	if ((error == SCSP_SOUND_OK) && (number != STREAM)) {
		_pieces_write(number);
	}
#endif
	printf("sample %lu %ld %lu %lu\n", (unsigned long)number, (long)error, (unsigned long)_samples[number].address,
	    (unsigned long)_samples[number].ring);
}

static void
_must_be(int32_t result, int32_t error)
{
	_refusals++;
	if (result == error) {
		_refused++;
	}
}

// What must be refused, and leave sound RAM as it is: _data holds something else than what is there.
static void
_wrong_calls(const scsp_sound_sample_t *forgotten)
{
	const scsp_sound_sample_t *const s16 = &_samples[0];
	const scsp_sound_sample_t *const s8 = &_samples[1];
	const scsp_sound_sample_t *const last = &_samples[SAMPLES - 1];
	const scsp_sound_sample_t over_driver = { .address = 0, .length = SHORT_SAMPLES, .pcm8b = true };
	const scsp_sound_sample_t longer = { .address = last->address, .length = SCSP_SOUND_RAM_SIZE, .pcm8b = false };
	scsp_sound_sample_t sample;

	// Past the end: by one, all of it, and an offset the length added to would wrap.
	_must_be(scsp_sound_sample_write(s16, LONG_SAMPLES, _data.words, 1), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s16, LONG_SAMPLES - 1, _data.words, 2), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s8, LONG_SAMPLES - 1, _data.bytes, 2), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s8, 1, _data.bytes, LONG_SAMPLES), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s8, UINT32_MAX, _data.bytes, 2), SCSP_SOUND_ERROR_ARGUMENT);
	// Nothing to write, nowhere to read it, 16-bit samples at an odd address.
	_must_be(scsp_sound_sample_write(s8, 0, _data.bytes, 0), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s8, 0, NULL, 1), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(NULL, 0, _data.bytes, 1), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(s16, 0, &_data.bytes[1], 1), SCSP_SOUND_ERROR_ARGUMENT);
	// Room that is nobody's.
	_must_be(scsp_sound_sample_write(&over_driver, 0, _data.bytes, 1), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(&longer, 0, _data.words, 1), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_write(forgotten, 0, _data.bytes, 1), SCSP_SOUND_ERROR_ARGUMENT);

	const uint32_t free_before = scsp_sound_free_get();

	_must_be(scsp_sound_sample_take(NULL, 1, true), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_take(&sample, 0, true), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_take(&sample, free_before + 1, true), SCSP_SOUND_ERROR_NO_ROOM);
	_must_be(scsp_sound_sample_take(&sample, UINT32_MAX, false), SCSP_SOUND_ERROR_NO_ROOM);
	_must_be(scsp_sound_sample_load(&sample, NULL, 1, true), SCSP_SOUND_ERROR_ARGUMENT);
	_must_be(scsp_sound_sample_load(&sample, &_data.bytes[1], 1, false), SCSP_SOUND_ERROR_ARGUMENT);

	_line("refused", _refused, _refusals);
	printf("free %lu\n", (unsigned long)(free_before - scsp_sound_free_get()));
}

static void
_fields(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static uint32_t
_play(uint32_t number)
{
	const scsp_sound_play_t play = { .oct = OCT, .fns = FNS, .level = 0, .pan = 0, .loop = false, .loop_start = 0 };

	return (scsp_sound_play(0, &_samples[number], &play) == SCSP_SOUND_OK) ? 0 : 1;
}

// Block n of the fifth sample is due before the slot enters block n - 1, 7.4 (n - 1) fields after the play. It is
// written some 4 fields before; in the control, after it.
static void
_stream(void)
{
#ifndef SOUND_PIECES_WHOLE
	const uint32_t blocks = (STREAM_SAMPLES + SCSP_SOUND_RING_BLOCK - 1) / SCSP_SOUND_RING_BLOCK;
	uint32_t block = 2;

	for (uint32_t field = 0; block < blocks; field++) {
#ifdef SOUND_PIECES_SHIFTED
		const uint32_t due = ((BLOCK_FIELDS + 1) * (block - 1)) + 3;
#else
		const uint32_t due = (BLOCK_FIELDS * (block - 1)) - 4;
#endif

		if (field == due) {
			const uint32_t at = block * SCSP_SOUND_RING_BLOCK;
			const uint32_t left = STREAM_SAMPLES - at;

			_write(STREAM, at, at, (left < SCSP_SOUND_RING_BLOCK) ? left : SCSP_SOUND_RING_BLOCK);
			block++;
		}
		_fields(1);
	}
#endif
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

int
main(void)
{
	scsp_sound_sample_t forgotten = { .address = 0x20000, .length = SHORT_SAMPLES, .pcm8b = true };

	_must_be(scsp_sound_sample_take(&forgotten, 1, true), SCSP_SOUND_ERROR_NOT_LOADED);
	_must_be(scsp_sound_sample_write(&forgotten, 0, _data.bytes, 1), SCSP_SOUND_ERROR_NOT_LOADED);
	_line("early", _refused, _refusals);
	_refused = 0;
	_refusals = 0;

	// A sample at the end of sound RAM, forgotten by the second start: the ones loaded after it don't reach it.
	scsp_sound_init();
	(void)scsp_sound_sample_take(&forgotten, scsp_sound_free_get() - (2 * SHORT_SAMPLES), true);
	(void)scsp_sound_sample_take(&forgotten, SHORT_SAMPLES, true);
	scsp_sound_init();

	for (uint32_t at = SCSP_SOUND_RAM_SIZE - scsp_sound_free_get(); at < SCSP_SOUND_RAM_SIZE; at += 2) {
		SOUND_RAM_WORDS[at / 2] = FILL;
	}

	for (uint32_t number = 0; number < SAMPLES; number++) {
		_load(number);
	}
	_wrong_calls(&forgotten);

#ifndef SOUND_PIECES_WHOLE
	_write(STREAM, 0, 0, 2 * SCSP_SOUND_RING_BLOCK);
#endif

	uint32_t play_errors = 0;

	for (uint32_t number = 0; number < STREAM; number++) {
		play_errors += _play(number);
		_fields((_made[number].length > SCSP_SOUND_SAMPLES_MAX) ? LONG_FIELDS : SHORT_FIELDS);
	}
	play_errors += _play(STREAM);
	_stream();
	_fields(LONG_FIELDS);

	printf("writes %lu\n", (unsigned long)_write_errors);
	printf("plays %lu\n", (unsigned long)play_errors);
	printf("done\n");

	while (true) {
		_fields(1);
	}
}
