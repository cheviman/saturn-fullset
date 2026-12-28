/**
 *    Name:         main.c
 *    Description:  A long sample on three slots at once (#1130), with a ring for each from
 *                  scsp_sound_sample_ring_take(): what the call refuses, the sound RAM it takes, and three plays at
 *                  three pitches that sdk/tests/sound_rings.py reads in --scsp-keys. SOUND_RINGS_ONE is the control:
 *                  the three slots play copies of one sample, so one ring. SOUND_RINGS_MARGIN measures on the SH-2
 *                  how long after a slot enters a ring's block the driver has the other one written, with three
 *                  streams entering theirs at the same time.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines on the SCI, numbers decimal. The keys' discs: "arguments <refused> <of them>", "noroom <error> <other
 *    untouched> <room left as it was>", "rings <bytes taken by two rings> <errors>", "ring <slot> <address>" for each,
 *    "stop", "done". The margin's: "margin <bits> <oct> <worst> <block> <late> <wrong>", worst and block in FRT ticks
 *    (PHI / 128), then "done".
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Sound RAM as the SH-2 sees it, not cached, as libjanus's scsp-internal.h has it.
#define SOUND_RAM(address)	(0x25A00000UL + (address))
#define VOICES		3
#define FIRST_SLOT	1
// How long the three sound before they are stopped: two seconds, more than a lap of the sample.
#define PLAY_FRAMES	120U

#define LONG_SAMPLES	(SCSP_SOUND_SAMPLES_MAX + SCSP_SOUND_RING_BLOCK)

// The margin's sample: block j holds j + 1 in every byte, so a ring's half tells which block it was given.
#define MARGIN_BLOCKS	20U
#define MARGIN_SAMPLES	(MARGIN_BLOCKS * SCSP_SOUND_RING_BLOCK)
// The blocks watched at each pitch: the one the slot enters k-th makes the driver write block k + 1.
#define MARGIN_ENTRIES	16U
// Octaves tried: 44,100 Hz, then twice, four and eight times.
#define MARGIN_OCTS	4
// Between two looks at the rings, in FRT ticks: 0.3 ms.
#define POLL_TICKS	64U
// FRT ticks a second at PHI / 128, PHI 26,874,100 Hz at 320 dots NTSC (ST-169-R1, table 1.1), and the SCSP's samples.
#define FRT_HZ		(26874100U / 128U)
#define SCSP_HZ		44100U

static void
_frames(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

#ifndef SOUND_RINGS_MARGIN
static void
_line(const char *name, int32_t a, int32_t b, int32_t c)
{
	char line[64];

	snprintf(line, sizeof(line), "%s %ld %ld %ld\n", name, (long)a, (long)b, (long)c);
	printf("%s", line);
}

static uint8_t _data[LONG_SAMPLES] __aligned(4);

static void
_keys(void)
{
	static scsp_sound_sample_t voices[VOICES];
	static scsp_sound_sample_t other;
	static scsp_sound_sample_t untouched;
	static scsp_sound_sample_t filler;
	scsp_sound_sample_t bad;
	int32_t refused = 0;
	int32_t of = 0;

	for (uint32_t i = 0; i < LONG_SAMPLES; i++) {
		_data[i] = (uint8_t)(((i * 7) & 0x3F) - 0x20);
	}

#define REFUSED(call, error)	do { of++; refused += ((call) == (error)); } while (false)
	REFUSED(scsp_sound_sample_ring_take(&other, &voices[0]), SCSP_SOUND_ERROR_NOT_LOADED);

	// A sample that scsp_sound_init() forgot lies past what is taken.
	scsp_sound_init();
	(void)scsp_sound_sample_take(&bad, LONG_SAMPLES, true);
	scsp_sound_init();
	REFUSED(scsp_sound_sample_ring_take(&other, &bad), SCSP_SOUND_ERROR_ARGUMENT);

	(void)scsp_sound_sample_load(&voices[0], _data, LONG_SAMPLES, true);
	(void)scsp_sound_sample_load(&bad, _data, SCSP_SOUND_SAMPLES_MAX, true);

	const uint32_t room = scsp_sound_free_get();

	REFUSED(scsp_sound_sample_ring_take(&other, &bad), SCSP_SOUND_ERROR_ARGUMENT);
	REFUSED(scsp_sound_sample_ring_take(NULL, &voices[0]), SCSP_SOUND_ERROR_ARGUMENT);
	REFUSED(scsp_sound_sample_ring_take(&other, NULL), SCSP_SOUND_ERROR_ARGUMENT);
	bad = voices[0];
	bad.ring = 0;
	REFUSED(scsp_sound_sample_ring_take(&other, &bad), SCSP_SOUND_ERROR_ARGUMENT);
	refused -= (scsp_sound_free_get() != room);
	_line("arguments", refused, of, 0);

#ifdef SOUND_RINGS_ONE
	voices[1] = voices[0];
	voices[2] = voices[0];
	_line("rings", 0, 0, 0);
#else
	int32_t errors = 0;

	errors += (scsp_sound_sample_ring_take(&voices[1], &voices[0]) != SCSP_SOUND_OK);
	// From a ring's own sample as from the first's.
	errors += (scsp_sound_sample_ring_take(&voices[2], &voices[1]) != SCSP_SOUND_OK);
	errors += (voices[1].address != voices[0].address) + (voices[2].address != voices[0].address);
	errors += (voices[1].length != LONG_SAMPLES) + (voices[2].pcm8b != true);
	_line("rings", (int32_t)(room - scsp_sound_free_get()), errors, 0);
#endif

	// Sound RAM filled until less than a ring is left: a long sample of the rest but one ring and 4 KiB.
	{
		const uint32_t ring = (SCSP_SOUND_RING_SAMPLES + 3U) & ~3U;
		const uint32_t length = scsp_sound_free_get() - ring - 4096U;

		(void)scsp_sound_sample_take(&filler, length, true);
		(void)memset(&other, 0x5A, sizeof(other));
		untouched = other;

		const uint32_t left = scsp_sound_free_get();
		const int32_t error = scsp_sound_sample_ring_take(&other, &voices[0]);

		_line("noroom", error, memcmp(&other, &untouched, sizeof(other)) == 0, scsp_sound_free_get() == left);
	}

	for (uint32_t i = 0; i < VOICES; i++) {
		_line("ring", (int32_t)(FIRST_SLOT + i), (int32_t)voices[i].ring, 0);
	}
	for (uint32_t i = 0; i < VOICES; i++) {
		// 22,050 Hz and a quarter and a half over: a rate the three refills keep up with (the margin's disc).
		const scsp_sound_play_t play = { .oct = -1, .fns = (uint16_t)(i * 256), .loop = true };

		(void)scsp_sound_play((uint8_t)(FIRST_SLOT + i), &voices[i], &play);
	}
	_frames(PLAY_FRAMES);
	printf("stop\n");
	for (uint32_t i = 0; i < VOICES; i++) {
		(void)scsp_sound_stop((uint8_t)(FIRST_SLOT + i));
	}
	_frames(12);
}
#else
static uint32_t _ticks;
static uint16_t _last;

static uint32_t
_now(void)
{
	const uint16_t count = cpu_frt_count_get();

	_ticks += (uint16_t)(count - _last);
	_last = count;
	return _ticks;
}

// The word of a ring's half that the refill writes last, holding value in its low byte.
static bool
_half_written(const scsp_sound_sample_t *voice, uint32_t half, uint32_t value)
{
	const uint32_t width = voice->pcm8b ? 1 : 2;
	const uint32_t at = ((half + 1) * SCSP_SOUND_RING_BLOCK * width) - 2;

	return (*(volatile uint16_t *)SOUND_RAM(voice->ring + at) & 0xFF) == value;
}

// The half's every word, after it is seen written.
static bool
_half_right(const scsp_sound_sample_t *voice, uint32_t half, uint32_t value)
{
	const uint32_t width = voice->pcm8b ? 1 : 2;
	const volatile uint16_t *words = (const volatile uint16_t *)SOUND_RAM(voice->ring + (half *
	    SCSP_SOUND_RING_BLOCK * width));

	for (uint32_t i = 0; i < (SCSP_SOUND_RING_BLOCK * width) / 2; i++) {
		if (words[i] != (uint16_t)((value << 8) | value)) {
			return false;
		}
	}
	return true;
}

static void
_margin_at(const scsp_sound_sample_t *voices, uint32_t count, int8_t oct)
{
	scsp_sound_part_t parts[VOICES];
	const uint32_t block = (uint32_t)((((uint64_t)SCSP_SOUND_RING_BLOCK * FRT_HZ) / SCSP_HZ) >> oct);
	int32_t worst = 0;
	int32_t late = 0;
	int32_t wrong = 0;

	for (uint32_t i = 0; i < count; i++) {
		parts[i] = (scsp_sound_part_t){
			.slot = (uint8_t)(FIRST_SLOT + i), .sample = &voices[i], .play = { .oct = oct, .loop = true }
		};
	}

	scsp_sound_sync();
	// Three HOLDs and the START, which keys them on and then is counted done.
	const uint16_t before = scsp_sound_done_get();

	(void)scsp_sound_play_together(parts, count);
	while ((uint16_t)(scsp_sound_done_get() - before) < (count + 1)) {
		(void)_now();
	}
	const uint32_t start = _now();

	for (uint32_t k = 1; k <= MARGIN_ENTRIES; k++) {
		// The slot enters block k of the sample, the ring's half k % 2: the driver gives the other block k + 1.
		const uint32_t entry = start + (k * block);
		const uint32_t half = (k + 1) % 2;
		const uint32_t value = k + 2;
		uint32_t waiting = (1U << count) - 1;
		uint32_t done[VOICES] = { 0 };

		while (waiting != 0 && (int32_t)(_now() - (entry + (2 * block))) < 0) {
			// Sound RAM read every POLL_TICKS only: a tight loop on it takes the 68000's bus.
			const uint32_t next = _now() + POLL_TICKS;

			while ((int32_t)(_now() - next) < 0) {
			}
			for (uint32_t i = 0; i < count; i++) {
				if ((waiting & (1U << i)) != 0 && _half_written(&voices[i], half, value)) {
					done[i] = _now();
					waiting &= ~(1U << i);
				}
			}
		}
		for (uint32_t i = 0; i < count; i++) {
			if ((waiting & (1U << i)) != 0) {
				late++;
				continue;
			}
			const int32_t after = (int32_t)(done[i] - entry);

			worst = (after > worst) ? after : worst;
			late += (after >= (int32_t)block);
		}
		// Read after the three are seen, so the check doesn't delay them; not past the block's own time.
		for (uint32_t i = 0; i < count && oct == 0; i++) {
			if ((waiting & (1U << i)) == 0) {
				wrong += !_half_right(&voices[i], half, value);
			}
		}
		if (waiting != 0) {
			break;
		}
	}

	for (uint32_t i = 0; i < count; i++) {
		(void)scsp_sound_stop((uint8_t)(FIRST_SLOT + i));
	}
	scsp_sound_sync();
	_frames(2);

	char line[64];

	snprintf(line, sizeof(line), "margin %lu %d %d %ld %lu %ld %ld\n", (unsigned long)count, voices[0].pcm8b ? 8 : 16, (int)oct, (long)worst,
	    (unsigned long)block, (long)late, (long)wrong);
	printf("%s", line);
}

static void
_margin(bool pcm8b)
{
	static scsp_sound_sample_t voices[VOICES];
	static uint16_t piece[SCSP_SOUND_RING_BLOCK] __aligned(4);
	const uint32_t width = pcm8b ? 1 : 2;

	scsp_sound_init();
	(void)scsp_sound_sample_take(&voices[0], MARGIN_SAMPLES, pcm8b);
	for (uint32_t j = 0; j < MARGIN_BLOCKS; j++) {
		(void)memset(piece, (int)(j + 1), SCSP_SOUND_RING_BLOCK * width);
		(void)scsp_sound_sample_write(&voices[0], j * SCSP_SOUND_RING_BLOCK, piece, SCSP_SOUND_RING_BLOCK);
	}
	for (uint32_t i = 1; i < VOICES; i++) {
		(void)scsp_sound_sample_ring_take(&voices[i], &voices[0]);
	}
	for (int8_t oct = 0; oct < MARGIN_OCTS; oct++) {
		// One stream first: what the measure gives where nothing else is being refilled.
		_margin_at(voices, 1, oct);
		_margin_at(voices, VOICES, oct);
	}
}
#endif

int
main(void)
{
#ifdef SOUND_RINGS_MARGIN
	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);
	_last = cpu_frt_count_get();
	_margin(true);
	_margin(false);
#else
	_keys();
#endif
	printf("done\n");

	while (true) {
		_frames(1);
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
	vdp2_tvmd_display_set();
}
