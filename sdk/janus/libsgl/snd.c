/**
 *    Name:         snd.c
 *    Description:  SGL's sound start and the CD's sound (#935): slInitSound and SND's functions, from spec/sgl/sound.md
 *    Version:      0.4.1
 *    Created:      24-12-2026
 *    Modified:     30-12-2026 (0.4.1: an effect that reads its ring as floats finds silence in it, #1238);
 *                  25-12-2026 (0.4.0: high holds the low notes, and a stop keeps the levels, as SGL's do, #1052);
 *                  25-12-2026 (0.3.0: the DSP effects of the program's own, over scsp/dsp.h, #1019);
 *                  24-12-2026 (0.2.0: the CD's level, over Janus's scsp/cd_level.h, #1005)
 *    Author:       Sebastian Toyos
 *
 *    The driver is Janus's (sdk/sound, scsp.h), which the program embeds with saturn_add_sound_driver(): the one a program
 *    gives is Sega's data and isn't used. Of the area map two things are read, which effects have a place and how large the
 *    area of the DSP's ring buffer is, since they decide which effects SGL runs (sound.md, SND_ChgEfct). Its addresses
 *    aren't: sound RAM is Janus's driver's, and each thing goes where scsp_sound_free_get() has room.
 *
 *    The analysis of the CD's sound is Janus's, whole and by bands, with a DSP program of Janus's own
 *    (scsp/cd_level.h): it needs neither SND_MoveData's data nor SND_ChgEfct's bank. The DSP runs one program, so while
 *    the analysis is on it is the analysis's, and SND_StopVlAnl gives it back to the effect. The names,
 *    the range, the fall in silence and what a stop leaves are SGL's as measured (sound.md, snd_analysis.txt); what stays
 *    ours, and why, is at LEVEL_TIME and at the bands.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scsp.h>

#include "include/sega_snd.h"
#include "include/sl_def.h"

/* What the functions that go through the driver's queue return (sound.md, SND_SetCdDaLev). */
#define SND_RETURN_OK		0
#define SND_RETURN_NO_ROOM	1

#define CHANNELS		2

/* The area map (sound.md, SND_MoveData): an area is 8 bytes, the kind and the number in the first, its address and its size
 * in three each, and FFFFH ends the map. */
#define MAP_AREA_BYTES		8
#define MAP_END			0xFF
#define MAP_KIND_SHIFT		4
#define MAP_NUMBER_MASK		0x0F
#define MAP_ADDRESS		1
#define MAP_ZERO		4
#define MAP_SIZE		5
#define MAP_KIND_RING		3

/* An effect (sound.md, SND_ChgEfct): its bytes, where each part is, and the room it needs in the ring's area. */
#define EFFECTS			16
#define EFFECT_BYTES		0x540
#define EFFECT_RBL		0x20	/* and the blocks in the byte after it */
#define EFFECT_COEF		0x40
#define EFFECT_MADRS		0xC0
#define EFFECT_MPRO		0x140
#define EFFECT_BLOCK_BYTES	0x0A00
#define EFFECT_ROOM_BYTES	0x40
#define EFFECT_RBL_SHIFT	8
#define EFFECT_BLOCKS_MASK	0x00FF

_Static_assert(EFFECT_MPRO + (SCSP_DSP_STEPS_MAX * SCSP_DSP_STEP_WORDS * sizeof(uint16_t)) == EFFECT_BYTES,
    "an effect ends with MPRO's last step");

/* Sound RAM as the SH-2 reaches it, cache-through (SCU User's Manual, Figure 1.5, "Sound Region"). */
#define SOUND_RAM(address)	((const uint16_t *)(0x25A00000UL + (address)))

/* The effects the map has a place for, a bit each, and the bytes of the ring's area. */
static uint16_t _map_effects;
static uint32_t _map_ring;

/* The effects moved, each in EFFECT_BYTES of the driver's sound RAM, and how many of its bytes have come. */
static struct {
	scsp_sound_sample_t room;
	uint32_t bytes;
} _effects[EFFECTS];

/* The ring's area, taken for the first effect that runs, and the effect chosen: 0 with none, its place in sound RAM. */
static uint32_t _ring;
static uint32_t _effect;

/* The CD's two channels as the program last set them, together in the slots' word at 16H (sound.md, SND_SetCdDaPan).
 * //? What Sega's driver starts them at isn't measured: 0, no sound of the CD's, which is what the SCSP's reset gives. */
static uint8_t _levels[CHANNELS];
static uint8_t _pans[CHANNELS];

/* Whether the CD's level is being measured. */
static bool _level_on;
/* The levels once the analysis is stopped: SND_StopVlAnl leaves them as they were (sound.md), and the DSP's outputs may be
 * an effect's from then on. 0 until the first. */
static scsp_cd_level_t _level_kept;

static uint32_t
_map_long(const uint8_t *bytes)
{
	return ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
}

static void
_map_read(const uint8_t *map, uint32_t size)
{
	_map_effects = 0;
	_map_ring = 0;
	if (map == NULL) {
		return;
	}
	for (uint32_t at = 0; (at + MAP_AREA_BYTES) <= size; at += MAP_AREA_BYTES) {
		const uint8_t * const area = &map[at];
		const uint32_t kind = area[0] >> MAP_KIND_SHIFT;
		const uint32_t number = area[0] & MAP_NUMBER_MASK;
		const uint32_t bytes = _map_long(&area[MAP_SIZE]);

		if ((area[0] == MAP_END) && (area[1] == MAP_END)) {
			return;
		}
		/* What isn't in sound RAM isn't an area. //? What SGL does with one isn't measured, nor a byte 4 that isn't
		 * 0: here it keeps a file that isn't a map from being read as one. */
		if ((area[MAP_ZERO] != 0) || ((_map_long(&area[MAP_ADDRESS]) + bytes) > SCSP_SOUND_RAM_SIZE)) {
			continue;
		}
		if (kind == SND_KD_DSP_PRG) {
			_map_effects |= (uint16_t)(1U << number);
		} else if ((kind == MAP_KIND_RING) && (number == 0) && (_map_ring == 0)) {
			_map_ring = bytes;
		}
	}
}

static void
_start(const void *map, uint32_t map_size)
{
	_map_read(map, map_size);
	for (uint32_t i = 0; i < EFFECTS; i++) {
		_effects[i].bytes = 0;
	}
	_ring = SCSP_DSP_RING_NONE;
	_effect = 0;
	for (uint32_t i = 0; i < CHANNELS; i++) {
		_levels[i] = 0;
		_pans[i] = 0;
	}
	/* Which stops the DSP. */
	scsp_sound_init();
	_level_on = false;
	_level_kept = (scsp_cd_level_t){ 0 };
}

static SndRet
_cdda_set(void)
{
	/* The driver's queue has Janus's 15 places, not the 7 of SGL's: a program that looks at the return gives the same
	 * again. A pair cut in two by a full queue is sent whole then. */
	for (uint32_t i = 0; i < CHANNELS; i++) {
		if (scsp_sound_cdda_level_set((i == 0) ? SCSP_SOUND_CDDA_LEFT : SCSP_SOUND_CDDA_RIGHT, _levels[i],
		    _pans[i]) != SCSP_SOUND_OK) {
			return SND_RETURN_NO_ROOM;
		}
	}
	return SND_RETURN_OK;
}

void
slInitSound(uint8_t *driver __unused, uint32_t driver_size __unused, uint8_t *map, uint32_t map_size)
{
	_start(map, map_size);
}

void
SND_Init(SndIniDt *data)
{
	_start((data != NULL) ? data->ara_adr : NULL, (data != NULL) ? data->ara_sz : 0);
}

SndRet
SND_ChgMap(SndAreaMap map __unused)
{
	/* A map says where Sega's driver has its data in sound RAM. Janus's places each by itself (scsp_sound_free_get()),
	 * so there is none to change; the call still waits for the driver. //? A file with several maps isn't measured: the
	 * areas are the first one's. */
	scsp_sound_sync();
	return SND_RETURN_OK;
}

SndRet
SND_SetCdDaLev(SndLev left, SndLev right)
{
	/* EFSDL is 3 bits, and SGL's command has the level times 20H in a byte: the same ones. */
	_levels[0] = left & SCSP_SOUND_CDDA_LEVEL_MAX;
	_levels[1] = right & SCSP_SOUND_CDDA_LEVEL_MAX;
	return _cdda_set();
}

SndRet
SND_SetCdDaPan(SndPan left, SndPan right)
{
	/* EFPAN's 5 bits. //? What SGL's driver does with a value above 31 isn't measured. */
	_pans[0] = (uint8_t)left & SCSP_SOUND_CDDA_PAN_LEFT;
	_pans[1] = (uint8_t)right & SCSP_SOUND_CDDA_PAN_LEFT;
	return _cdda_set();
}

void
SND_MoveData(uint16_t *data, uint32_t size, uint16_t kind, uint16_t number)
{
	/* SGL exception: SGL copies any data to the place the map has for it in sound RAM. Here only a DSP effect is
	 * copied, to a place of Janus's driver's, and its EFFECT_BYTES at most, where SGL copies past the area's end. The other
	 * kinds are what Sega's driver plays, tones and sequences in its formats: Janus's doesn't read them, and the
	 * functions that would play them aren't in libsgl, so a program that needs them doesn't link. */
	if ((kind != SND_KD_DSP_PRG) || (number >= EFFECTS) || ((_map_effects & (1U << number)) == 0) || (size == 0)) {
		return;
	}

	const uint32_t bytes = (size < EFFECT_BYTES) ? size : EFFECT_BYTES;

	/* The room is by bytes, since the size may be odd. It stays the number's: the next effect goes over it. */
	if ((_effects[number].bytes == 0) &&
	    (scsp_sound_sample_take(&_effects[number].room, EFFECT_BYTES, true) != SCSP_SOUND_OK)) {
		return;
	}
	(void)scsp_sound_sample_write(&_effects[number].room, 0, data, bytes);
	_effects[number].bytes = (bytes > _effects[number].bytes) ? bytes : _effects[number].bytes;
}

/* Gives the DSP to the effect chosen. */
static void
_effect_run(void)
{
	if (_effect == 0) {
		return;
	}

	scsp_dsp_program_t program = {
		.coef = SOUND_RAM(_effect + EFFECT_COEF),
		.madrs = SOUND_RAM(_effect + EFFECT_MADRS),
		.steps = SOUND_RAM(_effect + EFFECT_MPRO),
		.coef_count = SCSP_DSP_COEF_MAX,
		.madrs_count = SCSP_DSP_MADRS_MAX,
		.step_count = SCSP_DSP_STEPS_MAX,
		.rbl = (*SOUND_RAM(_effect + EFFECT_RBL) >> EFFECT_RBL_SHIFT) & SCSP_RBL_MASK
	};

	/* The effect's header doesn't say how its ring is read: its steps do. //? What SGL's driver leaves in the ring of an
	 * effect it loads isn't measured; this is what the program reads as silence. */
	program.ring_silence = scsp_dsp_program_ring_silence_get(&program);
	(void)scsp_dsp_program_load(&program, _ring);
}

SndRet
SND_ChgEfct(SndEfctBnkNum bank)
{
	/* With SGL the driver loads it 8 to 13 frames later, and here it is loaded when this returns. As with SGL it isn't
	 * heard by itself: the slots' sends and the outputs' levels stay as they were, at 0. //? How Sega's driver is told to
	 * set them isn't measured (sound.md), so libsgl has no way of its own: Janus's scsp_sound_dsp_send_set() and
	 * scsp_sound_dsp_return_set() (scsp/dsp.h) do it, on slPCMOn's slots too.
	 *
	 * SGL exception: an effect of which fewer than its 540H bytes were moved isn't run, whatever is in the rest of its
	 * place. //? What SGL does with one isn't measured. */
	if ((bank >= EFFECTS) || (_effects[bank].bytes < EFFECT_BYTES)) {
		return SND_RETURN_OK;
	}

	const uint16_t header = *SOUND_RAM(_effects[bank].room.address + EFFECT_RBL);
	const uint32_t room = SCSP_RING_BUFFER_BYTES((header >> EFFECT_RBL_SHIFT) & SCSP_RBL_MASK) +
	    ((uint32_t)(header & EFFECT_BLOCKS_MASK) * EFFECT_BLOCK_BYTES) + EFFECT_ROOM_BYTES;

	if (_map_ring < room) {
		return SND_RETURN_OK;
	}
	/* The whole area, which every effect that fits it then has: the blocks go right after the ring, as the map's area
	 * has them. 1, a queue with no room with SGL's, says here that sound RAM has none. */
	if ((_ring == SCSP_DSP_RING_NONE) &&
	    (scsp_sound_dsp_ring_take(&_ring, 0, _map_ring - SCSP_RING_BUFFER_BYTES(0)) != SCSP_SOUND_OK)) {
		return SND_RETURN_NO_ROOM;
	}

	_effect = _effects[bank].room.address;
	if (!_level_on) {
		_effect_run();
	}
	return SND_RETURN_OK;
}

/* The levels' time. SGL's rule is value = (value + |sample|) / 2, some 62.6 times a second (sound.md): a mean of the
 * samples' absolute values that halves every 16 ms in silence. A mean that halves in 16 ms has a time of 16 / ln 2, 23 ms.
 *
 * SGL exception: SGL's looks at one sample in some 700 and ours at every one. The mean is the same, and so is a level that
 * doesn't change. SGL's jumps from an update to the next with the sample it finds: worked out over SaturnRingLib's
 * sample01.mp3, its rule reaches 11,500 to 16,700, by which samples those are, and ours 8,200. So a meter drawn against
 * SGL's most, which that library's sample puts at 14.7k, comes out lower here, and steady. The jumps aren't made
 * (docs/decisions.md, #1052). */
#define LEVEL_TIME		23

/* The bands of each side, by their pitch from the lowest up: an octave and a half each, round 150, 1000 and 5600 Hz.
 *
 * SGL exception: SGL's are outputs 9 to 11 of the effect the program runs (at SND_StartVlAnl), and both sides are the same:
 * here they are of a program of Janus's, of each side's own sound. Measured with the effect SaturnRingLib loads, SGL's three
 * are of low, middle and high notes too: a sine of 40 to 250 Hz is the most in the first, one of 400 to 4000 in the second
 * and one of 6300 and over in the third. */
#define LEVEL_BANDS		3
#define LEVEL_BAND(hertz, of)	{ .centre = (hertz), .width = (hertz) - 1, .side = (of) }

static const scsp_cd_level_band_t _bands[CHANNELS * LEVEL_BANDS] = {
	LEVEL_BAND(150, SCSP_CD_LEVEL_LEFT), LEVEL_BAND(1000, SCSP_CD_LEVEL_LEFT), LEVEL_BAND(5600, SCSP_CD_LEVEL_LEFT),
	LEVEL_BAND(150, SCSP_CD_LEVEL_RIGHT), LEVEL_BAND(1000, SCSP_CD_LEVEL_RIGHT), LEVEL_BAND(5600, SCSP_CD_LEVEL_RIGHT)
};

SndRet
SND_StartVlAnl(void)
{
	/* SGL's queues a command for its driver and says 1 with no room: here 1 is the DSP not answering, the same to a
	 * program, whose next call may do.
	 *
	 * SGL exception: with SGL the DSP goes on running the effect, whose outputs 9 to 11 are the bands. Here the analysis is
	 * a DSP program itself, so the effect stops until SND_StopVlAnl, and the bands are the analysis's own. */
	_level_on = (scsp_cd_level_start(_bands, CHANNELS * LEVEL_BANDS, LEVEL_TIME) == SCSP_SOUND_OK);
	if (!_level_on) {
		_effect_run();
	}
	return _level_on ? SND_RETURN_OK : SND_RETURN_NO_ROOM;
}

SndRet
SND_StopVlAnl(void)
{
	/* Without an analysis the DSP is the effect's, or a Janus program's. */
	if (_level_on) {
		scsp_cd_level_get(&_level_kept);
		scsp_dsp_stop();
		_level_on = false;
		_effect_run();
	}
	return SND_RETURN_OK;
}

static void
_levels_get(scsp_cd_level_t *level)
{
	if (_level_on) {
		scsp_cd_level_get(level);
	} else {
		*level = _level_kept;
	}
}

void
SND_GetAnlTlVl(SndCdVlAnl *left, SndCdVlAnl *right)
{
	scsp_cd_level_t level;

	/* 0 with nothing playing, as measured (sound.md). */
	_levels_get(&level);
	*left = level.left;
	*right = level.right;
}

void
SND_GetAnlHzVl(SndCdHzSrVl *levels)
{
	scsp_cd_level_t level;

	/* SGL's names are the other way round from the notes': high is the band of the low ones and low that of the high ones
	 * (sound.md, SND_GetAnlHzVl). */
	_levels_get(&level);
	levels->high.left = level.bands[0];
	levels->mid.left = level.bands[1];
	levels->low.left = level.bands[2];
	levels->high.right = level.bands[LEVEL_BANDS];
	levels->mid.right = level.bands[LEVEL_BANDS + 1];
	levels->low.right = level.bands[LEVEL_BANDS + 2];
}
