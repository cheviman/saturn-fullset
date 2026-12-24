/**
 *    Name:         snd.c
 *    Description:  SGL's sound start and the CD's sound (#935): slInitSound and SND's functions, from spec/sgl/sound.md
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The driver is Janus's (sdk/sound, scsp.h), which the program embeds with saturn_add_sound_driver(): the driver and
 *    the area map a program gives are Sega's data, and neither is used. What a program sees of them is what these do.
 *
 *    Without a body, as what they give isn't measured (sound.md): SND_StartVlAnl, SND_StopVlAnl, SND_GetAnlTlVl and
 *    SND_GetAnlHzVl (the values with sound, and the DSP program they need), SND_ChgEfct (what the driver does with a
 *    bank) and SND_MoveData (its place comes from Sega's map). A program that calls one doesn't link.
 */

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

static void
_start(void)
{
	for (uint32_t i = 0; i < CHANNELS; i++) {
		_levels[i] = 0;
		_pans[i] = 0;
	}
	scsp_sound_init();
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
