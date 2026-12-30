/**
 *    Name:         main.c
 *    Description:  The test of sounds with a place (scsp/place.h, #1242): a sine moved round the listener and away, on it
 *                  and past the world's ends, coming and going for Doppler, a slot taken by another sound and one that
 *                  ended, the send by distance through dsp_effect's echo, the commands of a frame and their cost.
 *                  sdk/tests/sound_place.py has the same numbers and reads the sound.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control (SOUND_PLACE_SWAPPED) gives the listener's forward axis as its right one.
 *
 *    The lines on the SCI, numbers decimal: "wrong <what>: <got>, not <want>", "cycles <what> <cycles>", "wrong
 *    <checks that failed>" and "end".
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <scsp/place.h>

#include "../dsp_effect/echo.h"

#define SINE_PERIOD	64U
#define SINE_LOOPS	16U
#define SINE_SAMPLES	((SINE_PERIOD * SINE_LOOPS) + 1)
#define SINE_PEAK	16000

#define STEP_FRAMES	10U
#define DOPPLER_FRAMES	30U
#define SEND_FRAMES	60U

#define SLOT		0
#define SHOT_SLOT	1
#define SEND_SLOT	2

#define NEAR		4
#define FAR		40
#define ORBIT_RADIUS	8
#define ORBIT_STEPS	24U
#define AWAY_DEGREES	30

#define SPEED_OF_SOUND	340
#define SPEED		34

#define SEND_NEAR	3
#define SEND_FAR	7
#define ECHO_DELAY	1000
#define ECHO_SHIFT	1
#define PAN_LEFT	0x1F

#define CHECK(name, got, want) do { \
	const long _got = (long)(got); \
	const long _want = (long)(want); \
	if (_got != _want) { \
		printf("wrong %s: %ld, not %ld\n", (name), _got, _want); \
		_wrong++; \
	} \
} while (false)

static int16_t _sine[SINE_SAMPLES] __aligned(4);
static uint16_t _coef[ECHO_COEFS];
static uint16_t _madrs[ECHO_ADDRESSES];
static uint16_t _steps[ECHO_STEPS * ECHO_STEP_WORDS];
static scsp_sound_sample_t _sample;
static scsp_place_source_t _sources[SCSP_SLOT_COUNT];
static scsp_place_listener_t _listener;
static uint32_t _wrong;

static const scsp_sound_play_t _own = { .loop = true };

static void
_frames(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		CHECK("update", scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT), SCSP_SOUND_OK);
		vdp2_sync();
		vdp2_sync_wait();
	}
}

/* The source at degrees from the front, clockwise seen from above (90 is to the right), radius away. */
static void
_at(scsp_place_source_t *source, int32_t degrees, int32_t radius)
{
	fix16_t sin;
	fix16_t cos;

	fix16_sincos((angle_t)((degrees * 0x10000) / 360), &sin, &cos);
	source->position.x = radius * sin;
	source->position.y = 0;
	source->position.z = radius * cos;
}

static void
_xyz(fix16_vec3_t *v, int32_t x, int32_t y, int32_t z)
{
	v->x = x * FIX16(1.0);
	v->y = y * FIX16(1.0);
	v->z = z * FIX16(1.0);
}

static void
_positions(void)
{
	scsp_place_source_t * const source = &_sources[SLOT];

	/* The reference: all to the right at the near distance, TL 0 (and the control's: in front). */
	source->slot = SLOT;
	source->near_distance = NEAR * FIX16(1.0);
	source->far_distance = FAR * FIX16(1.0);
	_at(source, 90, NEAR);
	CHECK("play", scsp_place_source_play(&_listener, source, &_sample, &_own), SCSP_SOUND_OK);
	_frames(STEP_FRAMES);

	for (uint32_t i = 0; i < ORBIT_STEPS; i++) {
		_at(source, (int32_t)((i * 360) / ORBIT_STEPS), ORBIT_RADIUS);
		_frames(STEP_FRAMES);
	}

	static const int32_t inverse[] = { 4, 6, 8, 12, 16, 24, 32, 40, 80 };
	static const int32_t linear[] = { 4, 13, 22, 31, 40, 80 };

	for (uint32_t i = 0; i < (sizeof(inverse) / sizeof(inverse[0])); i++) {
		_at(source, AWAY_DEGREES, inverse[i]);
		_frames(STEP_FRAMES);
	}
	source->curve = SCSP_PLACE_CURVE_LINEAR;
	for (uint32_t i = 0; i < (sizeof(linear) / sizeof(linear[0])); i++) {
		_at(source, AWAY_DEGREES, linear[i]);
		_frames(STEP_FRAMES);
	}
	source->curve = SCSP_PLACE_CURVE_INVERSE;

	/* On the listener; half the near distance to the right; above; and the two at opposite ends of the world. */
	_xyz(&source->position, 0, 0, 0);
	_frames(STEP_FRAMES);
	_at(source, 90, NEAR / 2);
	_frames(STEP_FRAMES);
	_xyz(&source->position, 0, ORBIT_RADIUS, 0);
	_frames(STEP_FRAMES);
	_xyz(&source->position, 30000, 0, 0);
	_xyz(&_listener.position, -30000, 0, 0);
	_frames(STEP_FRAMES);
	_xyz(&_listener.position, 0, 0, 0);
}

static void
_doppler(void)
{
	scsp_place_source_t * const source = &_sources[SLOT];

	/* At rest; it comes, and goes; the listener goes to it; faster than sound either way. */
	static const struct {
		int16_t source_speed;
		int16_t listener_speed;
	} windows[] = {
		{ 0, 0 }, { -SPEED, 0 }, { SPEED, 0 }, { 0, SPEED }, { -1000, 0 }, { 1000, 0 }
	};

	_listener.sound_speed = SPEED_OF_SOUND * FIX16(1.0);
	for (uint32_t i = 0; i < (sizeof(windows) / sizeof(windows[0])); i++) {
		_xyz(&source->velocity, 0, 0, windows[i].source_speed);
		_xyz(&_listener.velocity, 0, 0, windows[i].listener_speed);
		for (uint32_t frame = 0; frame < DOPPLER_FRAMES; frame++) {
			/* From ahead, coming or going a little at a time. */
			_xyz(&source->position, 0, 0, ORBIT_RADIUS);
			source->position.z += (int32_t)frame * (source->velocity.z / 60);
			if (source->position.z < (NEAR * FIX16(1.0))) {
				source->position.z = NEAR * FIX16(1.0);
			}
			_frames(1);
		}
	}
	_xyz(&source->velocity, 0, 0, 0);
	_xyz(&_listener.velocity, 0, 0, 0);
	_listener.sound_speed = 0;
}

static void
_taken_and_ended(void)
{
	scsp_place_source_t * const source = &_sources[SLOT];
	const scsp_sound_play_t other = { .level = 32, .loop = true };

	/* Another sound on the slot: the source leaves it as it was played. */
	_at(source, 0, ORBIT_RADIUS);
	CHECK("play", scsp_sound_play(SLOT, &_sample, &other), SCSP_SOUND_OK);
	_at(source, 90, NEAR);
	_frames(STEP_FRAMES);
	CHECK("the taken source is let go", source->state.live, false);
	(void)scsp_sound_stop(SLOT);

	/* A sound that ended by itself, one pass of SINE_SAMPLES, and goes on being moved. */
	scsp_place_source_t * const shot = &_sources[SHOT_SLOT];
	static const scsp_sound_play_t once = { 0 };

	shot->slot = SHOT_SLOT;
	shot->near_distance = NEAR * FIX16(1.0);
	shot->far_distance = FAR * FIX16(1.0);
	_at(shot, 90, NEAR);
	CHECK("play", scsp_place_source_play(&_listener, shot, &_sample, &once), SCSP_SOUND_OK);
	_frames(2 * STEP_FRAMES);
	_at(shot, 0, NEAR);
	_frames(STEP_FRAMES);
	(void)scsp_sound_stop(SHOT_SLOT);
	shot->state.live = false;
}

/* The command queue's counter after the driver has taken everything. */
static uint16_t
_done(void)
{
	scsp_sound_sync();
	vdp2_sync();
	vdp2_sync_wait();
	return scsp_sound_done_get();
}

static void
_commands(void)
{
	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		static const scsp_sound_play_t silent = { .level = 0xFF };

		_sources[i] = (scsp_place_source_t) {
			.slot = (uint8_t)i, .near_distance = NEAR * FIX16(1.0), .far_distance = FAR * FIX16(1.0)
		};
		_at(&_sources[i], (int32_t)(i * 11), ORBIT_RADIUS);
		scsp_place_source_attach(&_sources[i], &silent);
	}

	uint16_t before = _done();

	CHECK("update", scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT), SCSP_SOUND_OK);
	CHECK("commands for 32 sources", (uint16_t)(_done() - before), SCSP_SLOT_COUNT / SCSP_SOUND_CHANGES_MAX);

	before = _done();
	CHECK("update", scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT), SCSP_SOUND_OK);
	CHECK("commands with nothing changed", (uint16_t)(_done() - before), 0);

	_at(&_sources[5], 90, ORBIT_RADIUS);
	before = _done();
	CHECK("update", scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT), SCSP_SOUND_OK);
	CHECK("commands for one source moved", (uint16_t)(_done() - before), 1);

	CHECK("33 sources", scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT + 1),
	    SCSP_SOUND_ERROR_ARGUMENT);
	CHECK("no sources", scsp_place_sources_update(&_listener, NULL, 1), SCSP_SOUND_ERROR_ARGUMENT);
}

/* The FRT counts an eighth of the SH-2's cycles; the interrupts are held off, so that they aren't counted. */
#define MEASURE(cycles, work) do { \
	const uint32_t _mask = cpu_intc_mask_get(); \
	cpu_intc_mask_set(15); \
	cpu_frt_count_set(0); \
	work; \
	(cycles) = 8 * (uint32_t)cpu_frt_count_get(); \
	cpu_intc_mask_set(_mask); \
} while (false)

/* 32 sources at once, the average of one. */
static uint32_t
_get_cycles(void)
{
	static volatile uint32_t sink;
	uint32_t cycles;

	MEASURE(cycles, {
		for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
			scsp_sound_play_t play;

			sink += scsp_place_source_get(&_listener, &_sources[i], &_own, &play);
			sink += play.level;
		}
	});
	return cycles / SCSP_SLOT_COUNT;
}

static void
_cycles(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		_at(&_sources[i], (int32_t)(i * 11), 5 + (int32_t)i);
		_xyz(&_sources[i].velocity, (int32_t)i, 0, -SPEED);
	}
	_listener.sound_speed = 0;
	printf("cycles get %lu\n", (unsigned long)_get_cycles());
	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		_sources[i].curve = SCSP_PLACE_CURVE_LINEAR;
	}
	printf("cycles get_linear %lu\n", (unsigned long)_get_cycles());
	_listener.sound_speed = SPEED_OF_SOUND * FIX16(1.0);
	_listener.send_near = SEND_NEAR;
	_listener.send_far = SEND_FAR;
	printf("cycles get_doppler_send %lu\n", (unsigned long)_get_cycles());
	_listener.send_near = 0;
	_listener.send_far = 0;

	/* A frame of 32 that all moved, and one of 32 that didn't: the send of the commands is in the first. */
	uint32_t cycles;

	(void)_done();
	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		/* Their slots play nothing: a level of their own that moves with the distance. */
		scsp_place_source_attach(&_sources[i], &_own);
		_at(&_sources[i], (int32_t)((i * 11) + 90), 6 + (int32_t)i);
	}
	MEASURE(cycles, (void)scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT));
	printf("cycles update_moved %lu\n", (unsigned long)(cycles / SCSP_SLOT_COUNT));
	(void)_done();
	MEASURE(cycles, (void)scsp_place_sources_update(&_listener, _sources, SCSP_SLOT_COUNT));
	printf("cycles update_still %lu\n", (unsigned long)(cycles / SCSP_SLOT_COUNT));
	_listener.sound_speed = 0;
}

static void
_send(uint32_t ring)
{
	echo_words(_coef, _madrs, _steps, ECHO_DELAY, ECHO_SHIFT);

	const scsp_dsp_program_t echo = {
		.coef = _coef, .madrs = _madrs, .steps = _steps,
		.coef_count = ECHO_COEFS, .madrs_count = ECHO_ADDRESSES, .step_count = ECHO_STEPS
	};

	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		_sources[i] = (scsp_place_source_t) { 0 };
	}
	CHECK("load", scsp_dsp_program_load(&echo, ring), SCSP_SOUND_OK);
	(void)scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, PAN_LEFT);

	/* All to the right, so that the left is the echo alone. */
	scsp_place_source_t * const source = &_sources[SEND_SLOT];
	static const int32_t distances[] = { 4, 22, 40 };

	source->slot = SEND_SLOT;
	source->near_distance = NEAR * FIX16(1.0);
	source->far_distance = FAR * FIX16(1.0);
	_listener.send_near = SEND_NEAR;
	_listener.send_far = SEND_FAR;
	_at(source, 90, NEAR);
	CHECK("play", scsp_place_source_play(&_listener, source, &_sample, &_own), SCSP_SOUND_OK);
	for (uint32_t i = 0; i < (sizeof(distances) / sizeof(distances[0])); i++) {
		_at(source, 90, distances[i]);
		_frames(SEND_FRAMES);
	}
	(void)scsp_sound_stop(SEND_SLOT);
	(void)scsp_sound_dsp_send_set(SEND_SLOT, 0, 0);
	_listener.send_near = 0;
	_listener.send_far = 0;
	scsp_dsp_stop();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	printf("start\n");

	for (uint32_t i = 0; i < SINE_SAMPLES; i++) {
		_sine[i] = (int16_t)fix16_int32_to(fix16_mul(FIX16(SINE_PEAK),
		    fix16_sin((angle_t)((i % SINE_PERIOD) * (0x10000U / SINE_PERIOD)))));
	}

	_listener.right.x = FIX16(1.0);
#ifdef SOUND_PLACE_SWAPPED
	_listener.right.x = 0;
	_listener.right.z = FIX16(1.0);
#endif

	uint32_t ring;

	scsp_sound_init();
	CHECK("load", scsp_sound_sample_load(&_sample, _sine, SINE_SAMPLES, false), SCSP_SOUND_OK);
	CHECK("ring", scsp_sound_dsp_ring_take(&ring, 0, 0), SCSP_SOUND_OK);
	/* The BIOS's own sound ends before: a silence tells them apart. */
	vdp2_tvmd_vblank_in_next_wait(2 * SEND_FRAMES);

	_positions();
	_doppler();
	_taken_and_ended();
	(void)scsp_sound_stop(SLOT);
	_send(ring);
	vdp2_tvmd_vblank_in_next_wait(SEND_FRAMES);
	_commands();
	_cycles();

	printf("wrong %lu\nend\n", (unsigned long)_wrong);
	while (true) {
	}
}
