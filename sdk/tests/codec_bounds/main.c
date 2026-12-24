/**
 *    Name:         main.c
 *    Description:  What damaged Cinepak pictures and FILM headers may write (#936): the output and the buffer are inside
 *                  guard bytes, and each case prints what the call returned, the bytes written inside and the ones outside
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>
#include <sega_gfs.h>
#include <sega_gfs_macros.h>
#include <sgl_cpk.h>

#include "cinepak.h"
#include "film.h"

#define TEST_TV_320X224	0x0000
#define FILES_OPEN	4
#define ENTRIES		16
#define FILL		0x5A

/* The output, 32x16 pixels of 15 bits, in the middle of what a picture twice as wide or three times as high passes. */
#define WIDTH		32
#define HEIGHT		16
#define LINE		(WIDTH * 2)
#define OUTPUT_AT	2048
#define OUTPUT_ROOM	8192
#define DATA_SIZE	2048

/* The movie's buffer: the header, a ring and a largest entry. The largest the damaged headers ask for is past it. */
#define BUFFER_SIZE	65536
#define BUFFER_GUARD	8192
#define UPDATES		300
#define STRIPS		2

#ifdef DECODE_UNSIZED
#define DECODE(line, w, h)	codec_cinepak_decode(&_decoder, _data, _data_size, _output(), (line))
#else
#define DECODE(line, w, h)	codec_cinepak_decode(&_decoder, _data, _data_size, _output(), (line), (w), (h))
#endif

static uint32_t _work[GFS_WORK_SIZE(FILES_OPEN) / sizeof(uint32_t)];
static GfsDirName _names[ENTRIES];
static GfsDirTbl _table;
static uint32_t _room[OUTPUT_ROOM / sizeof(uint32_t)];
static uint32_t _codebooks[CODEC_CINEPAK_MEMORY_SIZE(STRIPS, CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
static uint32_t _buffer[(BUFFER_SIZE + BUFFER_GUARD) / sizeof(uint32_t)];
static uint32_t _cpk_work[(CPK_15WORK_BSIZE + 3) / sizeof(uint32_t)];
static uint8_t _data[DATA_SIZE];
static uint32_t _data_size;
static codec_cinepak_t _decoder;
static codec_film_t _film;

static void *
_output(void)
{
	return (uint8_t *)_room + OUTPUT_AT;
}

static uint8_t *
_put16(uint8_t *to, uint32_t value)
{
	to[0] = (uint8_t)(value >> 8);
	to[1] = (uint8_t)value;
	return to + 2;
}

/* A key picture of one strip whose blocks are all the first entry of V1, white. */
static void
_picture(uint32_t width, uint32_t height)
{
	const uint32_t blocks = ((width + 3) / 4) * ((height + 3) / 4);
	const uint32_t strip = 12 + 10 + 4 + blocks;
	uint8_t *to = _data;

	(void)memset(_data, 0, sizeof(_data));
	_data_size = 10 + strip;
	to = _put16(to, 0);
	to = _put16(to, _data_size);
	to = _put16(to, width);
	to = _put16(to, height);
	to = _put16(to, 1);
	to = _put16(to, 0x1000);
	to = _put16(to, strip);
	to = _put16(to, 0);
	to = _put16(to, 0);
	to = _put16(to, height);
	to = _put16(to, width);
	to = _put16(to, 0x2200);
	to = _put16(to, 10);
	(void)memset(to, 0xFF, 4);
	to += 6;
	to = _put16(to, 0x3200);
	(void)_put16(to, 4 + blocks);
}

/* The bytes written in the output's width by height, and the others. */
static void
_written_print(const char *name, int32_t returned, uint32_t line, uint32_t width, uint32_t height)
{
	const uint8_t * const room = (const uint8_t *)_room;
	uint32_t inside = 0;
	uint32_t outside = 0;

	for (uint32_t i = 0; i < OUTPUT_ROOM; i++) {
		if (room[i] == FILL) {
			continue;
		}

		const uint32_t at = i - OUTPUT_AT;

		if (i >= OUTPUT_AT && at / line < height && at % line < width * 2) {
			inside++;
		} else {
			outside++;
		}
	}
	printf("%s: returned %ld, inside %lu, outside %lu\n", name, (long)returned, (unsigned long)inside,
	    (unsigned long)outside);
}

static void
_decode(const char *name, uint32_t picture_width, uint32_t picture_height, uint32_t line, uint32_t width, uint32_t height)
{
	_picture(picture_width, picture_height);
	(void)memset(_room, FILL, sizeof(_room));
	codec_cinepak_init(&_decoder, _codebooks, STRIPS, CODEC_CINEPAK_RGB555);

	const bool decoded = DECODE(line, width, height);

	_written_print(name, decoded, line, width, height);
}

static GfsHn
_open(const char *name)
{
	return GFS_Open(GFS_NameToId((int8_t *)(uintptr_t)name));
}

/* The header read, with the size the file has or another, and the buffer's guard after it. */
static void
_header(const char *name, uint32_t size, uint32_t buffer_size)
{
	const GfsHn file = _open(name);
	const CdcFile * const info = &file->flow.finfo.finfo;

	(void)memset(_buffer, FILL, sizeof(_buffer));
	codec_film_open(&_film, (fad_t)info->fad, (size != 0) ? size : (uint32_t)info->size, _buffer, buffer_size,
	    _codebooks, STRIPS);

	const uint32_t read = codec_film_header_read(&_film);
	uint32_t outside = 0;

	for (uint32_t i = buffer_size; i < sizeof(_buffer); i++) {
		outside += ((const uint8_t *)_buffer)[i] != FILL;
	}
	/* The header kept says the movie was taken: rounded up past 32 bits, the bytes read are 0 all the same. */
	printf("%s: returned %lu, %s, outside %lu\n", name, (unsigned long)read, (_film.header != NULL) ? "taken" : "refused",
	    (unsigned long)outside);
	GFS_Close(file);
}

#ifdef FILM_UNSIZED
#define OUTPUT_SET(lines)	(codec_film_output_set(&_film, _output(), LINE), true)
#else
#define OUTPUT_SET(lines)	codec_film_output_set(&_film, _output(), LINE, (lines))
#endif

/* A movie played until its first picture. read: its header before the output is set, as a program that looks at the size
 * does. */
static void
_play(const char *name, const char *how, bool read)
{
	const GfsHn file = _open(name);
	const CdcFile * const info = &file->flow.finfo.finfo;

	(void)memset(_room, FILL, sizeof(_room));
	codec_film_open(&_film, (fad_t)info->fad, (uint32_t)info->size, _buffer, BUFFER_SIZE, _codebooks, STRIPS);
	if (read) {
		(void)codec_film_header_read(&_film);
	}

	const bool set = OUTPUT_SET(HEIGHT);

	codec_film_start(&_film);
	for (uint32_t i = 0; i < UPDATES && !codec_film_picture_due(&_film) &&
	    codec_film_state_get(&_film) != CODEC_FILM_FAILED; i++) {
		codec_film_update(&_film);
		slSynch();
	}
	printf("%s: output %s, movie %s\n", how, set ? "set" : "refused",
	    (codec_film_state_get(&_film) == CODEC_FILM_FAILED) ? "failed" : "plays");
	_written_print(name, codec_film_picture_due(&_film), LINE, WIDTH, HEIGHT);
	codec_film_stop(&_film);
	GFS_Close(file);
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	(void)slIntFunction(codec_film_vblank_in);
	scsp_sound_init();
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_NAME;
	GFS_DIRTBL_NDIR(&_table) = ENTRIES;
	GFS_DIRTBL_DIRNAME(&_table) = _names;
	(void)GFS_Init(FILES_OPEN, _work, &_table);
	printf("start\n");

	_decode("exact", WIDTH, HEIGHT, LINE, WIDTH, HEIGHT);
	_decode("wider", 2 * WIDTH, HEIGHT, LINE, WIDTH, HEIGHT);
	_decode("taller", WIDTH, 3 * HEIGHT, LINE, WIDTH, HEIGHT);
	_decode("line", WIDTH, HEIGHT, LINE / 2, WIDTH, HEIGHT);
	_decode("odd", WIDTH - 2, HEIGHT - 3, LINE, WIDTH - 2, HEIGHT - 3);
	_decode("rounded", WIDTH, HEIGHT, LINE, WIDTH - 1, HEIGHT - 3);

	_header("GOOD.CPK", 0, BUFFER_SIZE);
	_header("SIZE.CPK", 0, BUFFER_SIZE);
	_header("PLACE.CPK", 0, BUFFER_SIZE);
	_header("LIMIT.CPK", 0, BUFFER_SIZE);
	_header("WRAP.CPK", UINT32_MAX, BUFFER_SIZE);
	_play("GOOD.CPK", "exact, not read", false);
	_play("GOOD.CPK", "exact, read", true);
	_play("WIDE.CPK", "a larger picture", false);
	_play("LONG.CPK", "larger, not read", false);
	_play("LONG.CPK", "larger, read", true);
	_play("TALL.CPK", "taller, not read", false);
	_play("TALL.CPK", "taller, read", true);

	/* SGL's file with a size below 0. */
	const GfsHn file = _open("GOOD.CPK");
	CpkCreatePara para = { .work_addr = _cpk_work, .work_size = CPK_15WORK_BSIZE, .buf_addr = _buffer,
		.buf_size = BUFFER_SIZE };

	file->flow.finfo.finfo.size = -1;
	printf("CPK size -1: %s\n", (CPK_CreateGfsMovie(&para, file) == NULL) ? "NULL" : "a movie");
	printf("end\n");
	while (true) {
		slSynch();
	}
}
