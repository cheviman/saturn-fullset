/**
 *    Name:         programs.c
 *    Description:  What the sample's two programs share (#1138, programs.h). sdk/tests/programs.py reads the lines it prints
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include "programs.h"

// The back screen's colour, in the last word of VDP2 VRAM, where the samples keep it.
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// The line's place, in dbgio's escape, whose rows and columns count from 1.
#define TEXT_AT		"\x1b[14;8H"

// The memory both CPUs write, past the cache. __uncached data is in the program's file, zeros and all, so a .PRG leaves these
// out and program_exec() writes them again.
#define SHARED_WORDS	8192
static volatile uint32_t _shared[SHARED_WORDS] __uncached;
static volatile uint32_t _slave_done __uncached;

// What each start finds as the build left it, however the memory was.
static volatile uint32_t _data_starts = 1;
static volatile uint32_t _bss_starts;

// A square wave of 32 samples at 44,100 Hz, 1,378 Hz, and its slot.
#define WAVE_SAMPLES	32
#define WAVE_HIGH	8192
#define NOTE_SLOT	4
#define NOTE_LEVEL	40
#define FIELDS_FOR_DRIVER	8

static void
_slave_work(void)
{
	for (uint32_t i = 0; i < SHARED_WORDS; i++) {
		_shared[i] = ~i;
	}
	_slave_done = 1;
}

static uint32_t
_slots_keyed(void)
{
	uint32_t keyed = 0;

	for (uint8_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		keyed += scsp_slot_kyonb_get(slot) ? 1 : 0;
	}
	return keyed;
}

static bool
_note_play(void)
{
	static int16_t wave[WAVE_SAMPLES];
	scsp_sound_sample_t sample;

	for (uint32_t i = 0; i < WAVE_SAMPLES; i++) {
		wave[i] = (i < (WAVE_SAMPLES / 2)) ? WAVE_HIGH : -WAVE_HIGH;
	}
	scsp_sound_init();
	if (scsp_sound_sample_load(&sample, wave, WAVE_SAMPLES, false) != SCSP_SOUND_OK) {
		return false;
	}

	const scsp_sound_play_t play = { .level = NOTE_LEVEL, .loop = true };

	if (scsp_sound_play(NOTE_SLOT, &sample, &play) != SCSP_SOUND_OK) {
		return false;
	}
	// The driver, on the sound CPU, is what keys the slot on.
	programs_wait(FIELDS_FOR_DRIVER);
	return scsp_slot_kyonb_get(NOTE_SLOT);
}

void
programs_start(const char *who)
{
	uint32_t dirty = 0;

	for (uint32_t i = 0; i < SHARED_WORDS; i++) {
		dirty += (_shared[i] != 0) ? 1 : 0;
	}
	_bss_starts++;
	printf("%s: shared words not zero %lu, data %lu, bss %lu\n", who, dirty, _data_starts, _bss_starts);
	_data_starts++;
	printf("%s: slots keyed %lu\n", who, _slots_keyed());

	cpu_dual_slave_set(_slave_work);
	cpu_dual_slave_notify();
	while (_slave_done == 0) {
	}
	printf("%s: slave works %s\n", who, (_shared[SHARED_WORDS - 1] == ~(SHARED_WORDS - 1UL)) ? "yes" : "no");
	printf("%s: driver works %s\n", who, _note_play() ? "yes" : "no");
}

void
programs_screen(rgb1555_t back, const char *text)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, back);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(TEXT_AT);
	dbgio_puts(text);
	dbgio_flush();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

void
programs_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

void
programs_go(const char *who, const char *name, const programs_hand_t *hand, bool picture_kept)
{
	// The other program is read in low work RAM, where neither has anything; it could be any memory that is free when this
	// is called.
	const program_exec_t next = {
		.name = name,
		.buffer = (void *)LWRAM(0),
		.buffer_size = LWRAM_SIZE,
		.message = hand,
		.message_size = sizeof(*hand),
		.picture_kept = picture_kept
	};

	// The slave is busy when it is stopped.
	cpu_dual_slave_notify();

	const int error = program_exec(&next);

	// Only when it couldn't: the disc is out, or the file isn't right.
	printf("%s: %s doesn't start, %d\n", who, name, error);
	programs_screen(RGB1555(1, 31, 0, 0), "THE DISC CAN'T BE READ");
	while (true) {
	}
}
