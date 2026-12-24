/**
 *    Name:         snd.c
 *    Description:  SGL's sound start and the CD's sound (#935): slInitSound and SND's functions, from spec/sgl/sound.md
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: the CD's level, over Janus's scsp/cd_level.h, #1005)
 *    Author:       Sebastian Toyos
 *
 *    The driver is Janus's (sdk/sound, scsp.h), which the program embeds with saturn_add_sound_driver(): the driver and
 *    the area map a program gives are Sega's data, and neither is used. What a program sees of them is what these do.
 *
 *    The analysis of the CD's sound is Janus's, whole and by bands, with a DSP program of Janus's own
 *    (scsp/cd_level.h): it needs neither SND_MoveData's data nor SND_ChgEfct's bank. //? The values SGL's gives with
 *    sound aren't measured (sound.md, #1004): these are Janus's, 0 to 32767, and a program that takes its levels against
 *    a fixed number may draw them longer or shorter than with SGL's.
 */

#include <stdbool.h>
#include <stdint.h>

#include <scsp.h>

#include "include/sega_snd.h"
#include "include/sl_def.h"

/* What the functions that go through the driver's queue return (sound.md, SND_SetCdDaLev). */
#define SND_RETURN_OK		0
#define SND_RETURN_NO_ROOM	1

#define CHANNELS		2

/* The CD's two channels as the program last set them, together in the slots' word at 16H (sound.md, SND_SetCdDaPan).
 * //? What Sega's driver starts them at isn't measured: 0, no sound of the CD's, which is what the SCSP's reset gives. */
static uint8_t _levels[CHANNELS];
static uint8_t _pans[CHANNELS];

/* Whether the CD's level is being measured: scsp_cd_level_get() keeps the last ones once it stops, and what SGL's gives
 * then isn't measured (//?, #1004). */
static bool _level_on;

static void
_start(void)
{
	for (uint32_t i = 0; i < CHANNELS; i++) {
		_levels[i] = 0;
		_pans[i] = 0;
	}
	/* Which stops the DSP. */
	scsp_sound_init();
	_level_on = false;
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
slInitSound(uint8_t *driver __unused, uint32_t driver_size __unused, uint8_t *map __unused, uint32_t map_size __unused)
{
	_start();
}

void
SND_Init(SndIniDt *data __unused)
{
	_start();
}

SndRet
SND_ChgMap(SndAreaMap map __unused)
{
	/* A map says where Sega's driver has its data in sound RAM. Janus's places each by itself (scsp_sound_free_get()),
	 * so there is none to change; the call still waits for the driver. */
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
SND_MoveData(uint16_t *data __unused, uint32_t size __unused, uint16_t kind __unused, uint16_t number __unused)
{
	/* SGL exception: SGL copies the data to the place Sega's map has for it in sound RAM, for Sega's driver to read:
	 * tones, sequences and DSP programs in that driver's formats (sound.md). Janus's driver doesn't read them and
	 * places its own data, so nothing is copied, as with slInitSound's driver and map. The functions that would play a
	 * tone or a sequence aren't in libsgl, so a program that needs them doesn't link; a DSP program is asked for by
	 * SND_ChgEfct, below. */
}

SndRet
SND_ChgEfct(SndEfctBnkNum bank __unused)
{
	/* SGL exception: SGL runs the DSP program moved to this bank (SND_MoveData). A DSP program in the format of Sega's
	 * driver isn't run here: a program that uses it to change its own sounds plays them without that effect, and one
	 * that uses it for the analysis has Janus's. //? What SGL's driver does with a bank isn't measured (#1004); the
	 * return is what its two calls gave (records/snd.txt). */
	return SND_RETURN_OK;
}

/* The three bands of each side: low, mid and high. //? SGL's come from a DSP program of Sega's and aren't measured
 * (#1004): these are an octave and a half each round 150, 1000 and 5600 Hz, ours. The time is short to follow the beat:
 * SaturnRingLib says SGL's levels change every 16 ms (srl_sound.hpp). */
#define LEVEL_TIME		16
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
	 * program, whose next call may do. */
	_level_on = (scsp_cd_level_start(_bands, CHANNELS * LEVEL_BANDS, LEVEL_TIME) == SCSP_SOUND_OK);
	return _level_on ? SND_RETURN_OK : SND_RETURN_NO_ROOM;
}

SndRet
SND_StopVlAnl(void)
{
	scsp_dsp_stop();
	_level_on = false;
	return SND_RETURN_OK;
}

static void
_levels_get(scsp_cd_level_t *level)
{
	*level = (scsp_cd_level_t){ 0 };
	if (_level_on) {
		scsp_cd_level_get(level);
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

	_levels_get(&level);
	levels->low.left = level.bands[0];
	levels->mid.left = level.bands[1];
	levels->high.left = level.bands[2];
	levels->low.right = level.bands[LEVEL_BANDS];
	levels->mid.right = level.bands[LEVEL_BANDS + 1];
	levels->high.right = level.bands[LEVEL_BANDS + 2];
}
