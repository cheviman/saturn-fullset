/**
 *    Name:         cpk.c
 *    Description:  SGL's Cinepak movies (#936), the 19 CPK functions of sgl_cpk.h, from spec/sgl/cinepak.md
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The player and the decoder are libcodec's (codec/film.h, codec/cinepak.h). What is SGL's here is the memory it
 *    takes from the program, its states' and commands' numbers, and its scales of volume and pan.
 *
 *    The sound is played by Janus's sound driver in its own sound RAM: with no driver loaded (scsp_sound_init) the movie
 *    is silent and goes by CPK_VblIn's V-blanks. The program's PCM buffer isn't used.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../libcodec/film.h"

#include "include/sega_gfs.h"
#include "include/sgl_cpk.h"

/* The strips SGL's work area has codebooks for (cinepak.md, CPK_Task). A picture of more is left as it was, and SGL
 * draws it with another strip's codebooks: //? no exception, as only one movie's pictures of three strips are known. */
#define CPK_STRIPS		2

/* The smallest ring buffer measured to work; 32768 gives NULL (cinepak.md, CPK_CreateGfsMovie). //? Where between the
 * two it starts to work isn't measured. */
#define CPK_RING_SIZE_MIN	65536U

/* The volume is DISDL, 0 to 7, 6 dB a step and 0 none (ST-077-R2, 4.2, DISDL), and Janus's level 0.375 dB a step of
 * attenuation up to 255. */
#define CPK_VOLUME_MAX		7
#define CPK_VOLUME_LEVELS	16
#define CPK_LEVEL_NONE		255
/* DIPAN, 5 bits. */
#define CPK_PAN_MASK		0x1F

/* A movie, at the work area's start; the codebooks take the rest. */
typedef struct {
	codec_film_t film;
	int32_t volume;
	int32_t pan;
	uint32_t work_size;
	bool resumed;
} cpk_movie_t;

#define CPK_WORK_SIZE(pixels)	(sizeof(cpk_movie_t) + CODEC_CINEPAK_MEMORY_SIZE(CPK_STRIPS, pixels))

_Static_assert(CPK_WORK_SIZE(CODEC_CINEPAK_RGB555) <= CPK_15WORK_BSIZE, "a movie of 15 bits in SGL's work area");
_Static_assert(CPK_WORK_SIZE(CODEC_CINEPAK_RGB888) <= CPK_24WORK_BSIZE, "a movie of 24 bits in SGL's work area");
_Static_assert(offsetof(CpkHeader, sample) == sizeof(codec_film_header_t) &&
    offsetof(CpkHeader, sample_total) == offsetof(codec_film_header_t, count), "both are the file's header");

static cpk_movie_t *
_movie(CpkHn handle)
{
	return (cpk_movie_t *)handle;
}

static void
_level(cpk_movie_t *movie)
{
	const uint8_t level = (movie->volume <= 0) ? CPK_LEVEL_NONE :
	    (uint8_t)((CPK_VOLUME_MAX - movie->volume) * CPK_VOLUME_LEVELS);

	codec_film_level_set(&movie->film, level, (uint8_t)(movie->pan & CPK_PAN_MASK));
}

bool
CPK_Init(void)
{
	return true;
}

void
CPK_VblIn(void)
{
	codec_film_vblank_in();
}

CpkHn
CPK_CreateGfsMovie(CpkCreatePara *para, GfsHn gfs)
{
	if ((para == NULL) || (gfs == NULL) || (para->buf_size < CPK_RING_SIZE_MIN) ||
	    (para->work_size < CPK_WORK_SIZE(CODEC_CINEPAK_RGB555))) {
		return NULL;
	}

	cpk_movie_t * const movie = (cpk_movie_t *)(void *)para->work_addr;
	const CdcFile * const file = &gfs->flow.finfo.finfo;

	if (file->size <= 0) {
		return NULL;
	}

	codec_film_open(&movie->film, (fad_t)file->fad, (uint32_t)file->size, para->buf_addr, para->buf_size, movie + 1,
	    CPK_STRIPS);
	movie->volume = CPK_VOLUME_MAX;
	movie->pan = 0;
	movie->work_size = para->work_size;
	movie->resumed = false;
	return movie;
}

void
CPK_DestroyGfsMovie(CpkHn handle)
{
	codec_film_stop(&_movie(handle)->film);
}

int32_t
CPK_PreloadHeader(CpkHn handle)
{
	/* //? What SGL returns when the disc isn't read isn't measured: 0 bytes here. */
	return (int32_t)codec_film_header_read(&_movie(handle)->film);
}

CpkHeader *
CPK_GetHeader(CpkHn handle)
{
	/* Before the header is read too (cinepak.md): it's where it goes. */
	return (CpkHeader *)(void *)_movie(handle)->film.buffer;
}

void
CPK_SetColor(CpkHn handle, CpkColorType color)
{
	cpk_movie_t * const movie = _movie(handle);

	if (color != CPK_COLOR_24BIT) {
		codec_film_pixels_set(&movie->film, CODEC_CINEPAK_RGB555);
	} else if (movie->work_size >= CPK_WORK_SIZE(CODEC_CINEPAK_RGB888)) {
		/* The codebooks of 24 bits don't fit in a work area of CPK_15WORK_BSIZE, and past it is the program's
		 * memory. //? What SGL does with one isn't measured. */
		codec_film_pixels_set(&movie->film, CODEC_CINEPAK_RGB888);
	}
}

void
CPK_SetDecodeAddr(CpkHn handle, void *address, int32_t line_bytes)
{
	/* SGL's interface gives no number of lines, here or in CPK_CreateGfsMovie: that the buffer takes the movie's height
	 * is the program's to see, from CPK_GetHeader after CPK_PreloadHeader (cinepak.md), as it is with SGL. The movie
	 * whose line is longer than line_bytes isn't taken: here, with its header read, the address stays the one it was, and
	 * else it fails when it starts. //? What SGL does with one, and with a line below 0, isn't measured. */
	(void)codec_film_output_set(&_movie(handle)->film, address, (line_bytes > 0) ? (uint32_t)line_bytes : 0,
	    CODEC_FILM_LINES_UNKNOWN);
}

void
CPK_SetVolume(CpkHn handle, int32_t volume)
{
	cpk_movie_t * const movie = _movie(handle);

	movie->volume = (volume > CPK_VOLUME_MAX) ? CPK_VOLUME_MAX : volume;
	_level(movie);
}

void
CPK_SetPan(CpkHn handle, int32_t pan)
{
	cpk_movie_t * const movie = _movie(handle);

	movie->pan = pan;
	_level(movie);
}

void
CPK_SetSpeed(CpkHn handle, int32_t speed, bool sound __unused)
{
	/* //? The sound at another speed than the normal one, which the third argument asks for, isn't measured: the movie
	 * is silent. Nor are speeds below 0: the normal one, as 0 is. */
	(void)codec_film_speed_set(&_movie(handle)->film, (speed > 0) ? (uint32_t)speed : 0);
}

void
CPK_Start(CpkHn handle)
{
	cpk_movie_t * const movie = _movie(handle);

	movie->resumed = false;
	codec_film_start(&movie->film);
}

void
CPK_Stop(CpkHn handle)
{
	codec_film_stop(&_movie(handle)->film);
}

bool
CPK_Pause(CpkHn handle, CpkPauseCmd command)
{
	cpk_movie_t * const movie = _movie(handle);
	codec_film_t * const film = &movie->film;

	switch (command) {
	case CPK_PAUSE_ON_AT_ONCE:
		return codec_film_pause(film, CODEC_FILM_PAUSE_NOW);
	case CPK_PAUSE_ON_KEYFRAME:
		return codec_film_pause(film, CODEC_FILM_PAUSE_KEY);
	case CPK_PAUSE_OFF:
		movie->resumed = codec_film_state_get(film) == CODEC_FILM_PAUSED;
		return codec_film_pause(film, CODEC_FILM_PAUSE_OFF);
	default:
		return false;
	}
}

void
CPK_Task(CpkHn handle)
{
	codec_film_update(&_movie(handle)->film);
}

bool
CPK_IsDispTime(CpkHn handle)
{
	return codec_film_picture_due(&_movie(handle)->film);
}

void
CPK_CompleteDisp(CpkHn handle)
{
	codec_film_picture_done(&_movie(handle)->film);
}

int32_t
CPK_GetTime(CpkHn handle)
{
	return (int32_t)codec_film_time_get(&_movie(handle)->film);
}

CpkPlayStatus
CPK_GetPlayStatus(CpkHn handle)
{
	const cpk_movie_t * const movie = _movie(handle);

	switch (codec_film_state_get(&movie->film)) {
	case CODEC_FILM_STOPPED:
		return CPK_STAT_PLAY_STOP;
	case CODEC_FILM_STARTING:
		return CPK_STAT_PLAY_START;
	case CODEC_FILM_READING:
		/* After a pause SGL's movie is at once at CPK_STAT_PLAY_TIME (cinepak.md, CPK_Pause); ours reads its sound
		 * from the disc again, some 20 V-blanks. */
		return movie->resumed ? CPK_STAT_PLAY_TIME : CPK_STAT_PLAY_HEADER;
	case CODEC_FILM_PLAYING:
		return CPK_STAT_PLAY_TIME;
	case CODEC_FILM_PAUSED:
		return CPK_STAT_PLAY_PAUSE;
	case CODEC_FILM_ENDED:
		return CPK_STAT_PLAY_END;
	case CODEC_FILM_FAILED:
	default:
		return CPK_STAT_PLAY_ERR_STOP;
	}
}
