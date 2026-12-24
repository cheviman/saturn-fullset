/**
 *    Name:         main.c
 *    Description:  SGL's Cinepak movies on libsgl (#936): each part (SGL_CPK_PART) makes the calls of one part of
 *                  spec/sgl/records/cpk.txt and prints what they gave in that record's words. sdk/tests/sgl_cpk.py
 *                  compares the lines
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A control (CONTROL_<name>) replaces one function by nothing: its lines must differ then.
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <scsp.h>

#include <sgl.h>

#include <sega_gfs.h>
#include <sega_gfs_macros.h>
#include <sgl_cpk.h>

#define TEST_TV_320X224		0x0000

#ifdef CONTROL_CPK_CompleteDisp
#define CPK_CompleteDisp(h)	((void)(h))
#endif
#ifdef CONTROL_CPK_Pause
#define CPK_Pause(h, c)		((void)(h), (void)(c), 1)
#endif
#ifdef CONTROL_CPK_SetColor
#define CPK_SetColor(h, c)	((void)(h), (void)(c))
#endif
#ifdef CONTROL_CPK_SetPan
#define CPK_SetPan(h, p)	((void)(h), (void)(p))
#endif
#ifdef CONTROL_CPK_SetSpeed
#define CPK_SetSpeed(h, s, a)	((void)(h), (void)(s), (void)(a))
#endif
#ifdef CONTROL_CPK_SetVolume
#define CPK_SetVolume(h, v)	((void)(h), (void)(v))
#endif
#ifdef CONTROL_CPK_Stop
#define CPK_Stop(h)		((void)(h))
#endif

#define FILES_OPEN		4
#define ENTRIES			16

#define WIDTH			160
#define HEIGHT			112
#define LINE_15			(WIDTH * 2)
#define LINE_24			(WIDTH * 4)
#define LINE_LONG		512
#define PIXELS_SIZE		(LINE_24 * HEIGHT)
#define FILL			0x5A

#define RING_SIZE		131072
/* The record's PCM buffer, in sound RAM. */
#define PCM_ADDRESS		0x25A20000UL
#define PCM_SIZE		65536

/* A movie of these is 122 V-blanks, and the slowest play here 481. */
#define PLAY_VBLANKS_MAX	700
#define EVENTS_MAX		64
#define TEXT_SIZE		20480

/* The SCSP's slot registers (ST-077-R2, 4.2): 0CH, SDIR and TL in its low byte, and 16H, DISDL, DIPAN, EFSDL and EFPAN. */
#define SLOT_LEVEL(n)		(*(volatile uint16_t *)(0x25B0000CUL + ((n) * 0x20UL)))
#define SLOT_PAN(n)		(*(volatile uint16_t *)(0x25B00016UL + ((n) * 0x20UL)))

typedef struct {
	bool is_state;
	int32_t value;
	uint32_t vblank;
	int32_t time;
	uint32_t crc;
} event_t;

static uint32_t _work[GFS_WORK_SIZE(FILES_OPEN) / sizeof(uint32_t)];
static GfsDirName _names[ENTRIES];
static GfsDirTbl _table;
static uint32_t _cpk_work[(CPK_24WORK_BSIZE + 3) / sizeof(uint32_t)];
static uint32_t _ring[RING_SIZE / sizeof(uint32_t)] __section(".bss");
static uint32_t _pixels[PIXELS_SIZE / sizeof(uint32_t)];
static event_t _events[EVENTS_MAX];
static uint32_t _crc_table[256];
static volatile uint32_t _vblanks;
static GfsHn _file;
static int32_t _state;
static char _text[TEXT_SIZE];
static int _text_length;

/* The lines are kept and sent once the part is over: the SCI's characters would take the frames being counted. */
static void
say(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	_text_length += vsnprintf(&_text[_text_length], sizeof(_text) - (size_t)_text_length, format, args);
	va_end(args);
}

static void
vblank(void)
{
	_vblanks++;
#ifndef CONTROL_CPK_VblIn
	CPK_VblIn();
#endif
}

static uint32_t
crc_get(const uint8_t *data, uint32_t size)
{
	uint32_t crc = 0xFFFFFFFFUL;

	while (size-- != 0) {
		crc = (crc >> 8) ^ _crc_table[(crc ^ *data++) & 0xFF];
	}
	return ~crc;
}

static void
crc_init(void)
{
	for (uint32_t i = 0; i < 256; i++) {
		uint32_t c = i;

		for (uint32_t bit = 0; bit < 8; bit++) {
			c = ((c & 1) != 0) ? ((c >> 1) ^ 0xEDB88320UL) : (c >> 1);
		}
		_crc_table[i] = c;
	}
}

static CpkHn
create(const char *name, uint32_t ring_size)
{
	CpkCreatePara para;

	(void)memset(&para, 0, sizeof(para));
	para.work_addr = _cpk_work;
	para.work_size = CPK_24WORK_BSIZE;
	para.buf_addr = _ring;
	para.buf_size = ring_size;
	para.pcm_addr = (uint16_t *)PCM_ADDRESS;
	para.pcm_size = PCM_SIZE;

	(void)memset(_pixels, FILL, sizeof(_pixels));
	_file = GFS_Open(GFS_NameToId((int8_t *)(uintptr_t)name));

	const CpkHn movie = CPK_CreateGfsMovie(&para, _file);

	if (movie == NULL) {
		say("%s NULL\n", name);
		GFS_Close(_file);
		return NULL;
	}
	say("%s created\n", name);
	say("  state after the create -> %d\n", CPK_GetPlayStatus(movie));
	say("  time -> %ld\n", (long)CPK_GetTime(movie));
	say("  header before the preload: %s\n", (CPK_GetHeader(movie) != NULL) ? "yes" : "no");
	say("  CPK_PreloadHeader -> %ld\n", (long)CPK_PreloadHeader(movie));
	say("  state -> %d\n", CPK_GetPlayStatus(movie));

	const CpkHeader * const header = CPK_GetHeader(movie);

	say("  film=%08lX\n%lu size_header\n  version=%08lX\n", (unsigned long)header->film,
	    (unsigned long)header->size_header, (unsigned long)header->version);
	say("%lux%lu color %u channels %u bits %u compress %u rate field =%08lX\n", (unsigned long)header->width,
	    (unsigned long)header->height, header->color, header->sound_channel, header->sound_smpling_bit,
	    header->sound_compress, (unsigned long)header->sound_smpling_rate);
	say("  scale %lu samples %lu\n", (unsigned long)header->time_scale_film, (unsigned long)header->sample_total);

	CPK_SetColor(movie, CPK_COLOR_15BIT);
	CPK_SetDecodeAddr(movie, _pixels, LINE_15);
	_state = CPK_STAT_PLAY_STOP;
	return movie;
}

static void
destroy(CpkHn movie)
{
	CPK_DestroyGfsMovie(movie);
	GFS_Close(_file);
}

/* The record's loop: up to so many pictures (0 for all), each with its CRC-32 of so many bytes (0 for none). Every
 * change of the state is an event; from what the state was in the play before. Returns the pictures shown. */
static uint32_t
play(CpkHn movie, uint32_t pictures, uint32_t crc_size)
{
	uint32_t shown = 0;
	uint32_t count = 0;
	const uint32_t start = _vblanks;

	while ((_vblanks - start) < PLAY_VBLANKS_MAX && count < (EVENTS_MAX - 1)) {
		CPK_Task(movie);

		const int32_t state = CPK_GetPlayStatus(movie);

		if (state != _state) {
			_events[count++] = (event_t){ .is_state = true, .value = state, .vblank = _vblanks - start };
			_state = state;
		}
		if (state == CPK_STAT_PLAY_END) {
			break;
		}
		if (CPK_IsDispTime(movie)) {
			event_t * const event = &_events[count++];

			*event = (event_t){ .value = (int32_t)shown, .vblank = _vblanks - start, .time = CPK_GetTime(movie) };
			event->crc = (crc_size != 0) ? crc_get((const uint8_t *)_pixels, crc_size) : 0;
			CPK_CompleteDisp(movie);
			shown++;
			if (shown == pictures) {
				break;
			}
		}
		slSynch();
	}

	for (uint32_t i = 0; i < count; i++) {
		const event_t * const event = &_events[i];

		if (event->is_state) {
			say(" state %ld at %lu\n", (long)event->value, (unsigned long)event->vblank);
		} else {
			say(" frame %ld at %lu time %ld crc=%08lX\n", (long)event->value, (unsigned long)event->vblank,
			    (long)event->time, (unsigned long)event->crc);
		}
	}
	return shown;
}

static void
play_whole(CpkHn movie, uint32_t crc_size)
{
	say("shown -> %lu\n", (unsigned long)play(movie, 0, crc_size));
	say("time at the end -> %ld\n", (long)CPK_GetTime(movie));
}

static void __unused
part_15(void)
{
	const CpkHn movie = create("NOSND.CPK", RING_SIZE);

	CPK_Start(movie);
	say("state after CPK_Start -> %d\n", CPK_GetPlayStatus(movie));
	_state = CPK_STAT_PLAY_START;
	play_whole(movie, LINE_15 * HEIGHT);

	uint32_t written = 0;

	for (uint32_t i = LINE_15 * HEIGHT; i < PIXELS_SIZE; i++) {
		written += ((const uint8_t *)_pixels)[i] != FILL;
	}
	say("bytes written past the picture -> %lu\n", (unsigned long)written);
	destroy(movie);
}

static void __unused
part_lines(void)
{
	const uint8_t * const pixels = (const uint8_t *)_pixels;
	uint32_t in = 0;
	uint32_t out = 0;

	CpkHn movie = create("NOSND.CPK", RING_SIZE);

	CPK_SetDecodeAddr(movie, _pixels, LINE_LONG);
	CPK_Start(movie);
	_state = CPK_STAT_PLAY_START;
	say("shown -> %lu\n", (unsigned long)play(movie, 1, 0));
	for (uint32_t y = 0; y < HEIGHT; y++) {
		for (uint32_t x = 0; x < LINE_LONG; x++) {
			const bool written = pixels[(y * LINE_LONG) + x] != FILL;

			in += written && (x < LINE_15);
			out += written && (x >= LINE_15);
		}
	}
	say("lines of 512 bytes: written in the first 320 of each -> %lu\n", (unsigned long)in);
	say("in the other 192 -> %lu\n", (unsigned long)out);
	CPK_Stop(movie);
	say("state after CPK_Stop -> %d\n", CPK_GetPlayStatus(movie));
	destroy(movie);

	movie = create("NOSND.CPK", RING_SIZE);
	CPK_SetColor(movie, CPK_COLOR_24BIT);
	CPK_SetDecodeAddr(movie, _pixels, LINE_24);
	CPK_Start(movie);
	_state = CPK_STAT_PLAY_START;
	say("shown -> %lu\n", (unsigned long)play(movie, 3, LINE_24 * HEIGHT));
	destroy(movie);
}

/* Janus's driver keeps DISDL at 7 or 0 and the volume in TL, so the slot's words are its own, not the record's: the pan
 * and the attenuation, in TL's 0.375 dB steps (ST-077-R2, 4.2), are what the two calls change. */
static void
slot_print(void)
{
	say("slot 0: pan %u, attenuation %u\n", (SLOT_PAN(0) >> 8) & 0x1F, SLOT_LEVEL(0) & 0xFF);
}

static void __unused
part_sound(void)
{
	const uint32_t size = LINE_15 * HEIGHT;
	const CpkHn movie = create("SND.CPK", RING_SIZE);

	CPK_Start(movie);
	_state = CPK_STAT_PLAY_START;
	say("[5 frames]\n");
	(void)play(movie, 5, size);
	slot_print();
	CPK_SetVolume(movie, 3);
	CPK_SetPan(movie, 5);
	say("[volume 3, pan 5, 2 frames]\n");
	_state = -2;
	(void)play(movie, 2, size);
	slot_print();

	say("CPK_Pause(at once) -> %d\n", CPK_Pause(movie, CPK_PAUSE_ON_AT_ONCE));
	say("[paused, 20 turns]\n");

	int32_t time = 0;

	for (uint32_t i = 0; i < 20; i++) {
		CPK_Task(movie);
		if (CPK_IsDispTime(movie)) {
			say(" a picture due\n");
			CPK_CompleteDisp(movie);
		}
		if (i == 9) {
			time = CPK_GetTime(movie);
		}
		slSynch();
	}
	say("state -> %d\n", CPK_GetPlayStatus(movie));
	say("time moved in 10 frames -> %ld\n", (long)(CPK_GetTime(movie) - time));
	say("CPK_Pause(off) -> %d\n", CPK_Pause(movie, CPK_PAUSE_OFF));
	say("[3 frames]\n");
	_state = -2;
	(void)play(movie, 3, size);

	say("CPK_Pause(on a key frame) -> %d\n", CPK_Pause(movie, CPK_PAUSE_ON_KEYFRAME));
	say("[until it pauses]\n");
	for (uint32_t i = 0; i < PLAY_VBLANKS_MAX && CPK_GetPlayStatus(movie) != CPK_STAT_PLAY_PAUSE; i++) {
		CPK_Task(movie);
		if (CPK_IsDispTime(movie)) {
			say(" time %ld\n", (long)CPK_GetTime(movie));
			CPK_CompleteDisp(movie);
		}
		slSynch();
	}
	say("state -> %d\n", CPK_GetPlayStatus(movie));
	say("CPK_Pause(off) -> %d\n", CPK_Pause(movie, CPK_PAUSE_OFF));
	say("[to the end]\n");
	_state = -2;
	play_whole(movie, size);
	destroy(movie);
}

static void __unused
part_speeds(void)
{
	static const int32_t speeds[] = { 0, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x10000 };

	for (uint32_t i = 0; i < (sizeof(speeds) / sizeof(speeds[0])); i++) {
		const CpkHn movie = create("NOSND.CPK", RING_SIZE);

		CPK_Start(movie);
		CPK_SetSpeed(movie, speeds[i], FALSE);
		_state = CPK_STAT_PLAY_START;
		say("[speed=%08lX\n", (unsigned long)speeds[i]);
		play_whole(movie, 0);
		destroy(movie);
	}
}

static void __unused
part_rings(void)
{
	static const uint32_t rings[] = { 0x1000, 0x4000, 0x8000, 0x10000, 0x20000 };

	for (uint32_t i = 0; i < (sizeof(rings) / sizeof(rings[0])); i++) {
		say("ring=%08lX\n", (unsigned long)rings[i]);

		const CpkHn movie = create("NOSND.CPK", rings[i]);

		if (movie != NULL) {
			destroy(movie);
		}
	}

	CpkHn movie = create("NOSND.CPK", RING_SIZE);

	CPK_Start(movie);
	_state = CPK_STAT_PLAY_START;
	say("shown -> %lu\n", (unsigned long)play(movie, 0, 0));
	CPK_Start(movie);
	say("CPK_Start after the end: state -> %d\n", CPK_GetPlayStatus(movie));
	for (uint32_t i = 0; i < 10; i++) {
		CPK_Task(movie);
		slSynch();
	}
	say("10 frames later: state -> %d\n", CPK_GetPlayStatus(movie));
	say("time -> %ld\n", (long)CPK_GetTime(movie));
	destroy(movie);

	movie = create("NOSND.CPK", RING_SIZE);
	say("CPK_Pause(at once) before CPK_Start -> %d\n", CPK_Pause(movie, CPK_PAUSE_ON_AT_ONCE));
	say("state -> %d\n", CPK_GetPlayStatus(movie));
	CPK_Start(movie);
	say("state after CPK_Start -> %d\n", CPK_GetPlayStatus(movie));
	for (uint32_t i = 0; i < 30; i++) {
		CPK_Task(movie);
		slSynch();
	}
	say("30 frames later: state -> %d\n", CPK_GetPlayStatus(movie));
	(void)CPK_Pause(movie, CPK_PAUSE_OFF);
	_state = -2;
	say("shown of 3 after CPK_PAUSE_OFF -> %lu\n", (unsigned long)play(movie, 3, 0));
	CPK_Stop(movie);
	say("CPK_Stop: state -> %d\n", CPK_GetPlayStatus(movie));
	say("time -> %ld\n", (long)CPK_GetTime(movie));
	destroy(movie);
}

static void __unused
part_strips(void)
{
	static const char * const names[] = { "ONE.CPK", "THREE.CPK", "ODD.CPK" };

	for (uint32_t i = 0; i < (sizeof(names) / sizeof(names[0])); i++) {
		const CpkHn movie = create(names[i], RING_SIZE);

		CPK_Start(movie);
		_state = CPK_STAT_PLAY_START;
		play_whole(movie, LINE_15 * HEIGHT);
		destroy(movie);
	}
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	scsp_sound_init();
	crc_init();
	GFS_DIRTBL_TYPE(&_table) = GFS_DIR_NAME;
	GFS_DIRTBL_DIRNAME(&_table) = _names;
	GFS_DIRTBL_NDIR(&_table) = ENTRIES;
	(void)GFS_Init(FILES_OPEN, _work, &_table);
	slIntFunction(vblank);
	slSynch();

	say("start\n");
	say("CPK_Init -> %d\n", CPK_Init());
#if SGL_CPK_PART == 1
	part_15();
#elif SGL_CPK_PART == 2
	part_lines();
#elif SGL_CPK_PART == 3
	part_sound();
#elif SGL_CPK_PART == 4
	part_speeds();
#elif SGL_CPK_PART == 5
	part_rings();
#else
	part_strips();
#endif
	say("end\n");
	(void)fputs(_text, stdout);
	while (true) {
		slSynch();
	}
}
