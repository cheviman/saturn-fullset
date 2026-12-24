/**
 *    Name:         main.c
 *    Description:  SGL's sound functions on libsgl (#935). Part 1 makes the calls of spec/sgl/records/pcm.txt and of the
 *                  second part of snd.txt, and prints what they returned and the SCSP's registers after them; part 2
 *                  plays four sounds of noise whose samples sdk/tests/sgl_sound.py looks for in the audio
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

#include <janus.h>

#include <sgl.h>
#include <sega_cdc.h>
#include <sega_snd.h>

#ifdef CONTROL_slInitSound
#define SND_Init(d)		((void)(d))
#define slInitSound(a, b, c, d)	((void)(a), (void)(b), (void)(c), (void)(d))
#endif
#ifdef CONTROL_slPCMOff
#define slPCMOff(p)		((void)(p), true)
#endif
#ifdef CONTROL_slPCMParmChange
#define slPCMParmChange(p)	((void)(p), true)
#endif
#ifdef CONTROL_SND_SetCdDaLev
#define SND_SetCdDaLev(l, r)	((void)(l), (void)(r), 0)
#endif
#ifdef CONTROL_SND_SetCdDaPan
#define SND_SetCdDaPan(l, r)	((void)(l), (void)(r), 0)
#endif

#define TEST_TV_320X224	0x0000
#define PITCH_11025	0x7000
#define PITCH_44100	0x0000
#define PITCH_CHANGED	0x6800
#define LEVEL_FULL	127
#define SAMPLES_SIZE	131072
#define END_FRAMES_MAX	200
#define TEXT_SIZE	8192
/* The noise: the C standard's example generator, its bits 16 to 29, less 8192: 14 bits, so that two sounds can't clip. */
#define LCG_MUL		1103515245UL
#define LCG_ADD		12345UL
#define NOISE_MASK	0x3FFF
#define NOISE_MIDDLE	8192

/* A slot's words at 0CH (TL in its low byte), 10H (the pitch) and 16H (DISDL, DIPAN, EFSDL, EFPAN) (ST-077-R2, 4.2). */
#define SLOT_WORD(slot, at)	(*(volatile uint16_t *)(0x25B00000UL + ((slot) * 0x20UL) + (at)))

static uint8_t _samples[SAMPLES_SIZE + 1] __section(".bss") __aligned(4);
static char _text[TEXT_SIZE];
static int _text_length;

static void
say(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	_text_length += vsnprintf(&_text[_text_length], sizeof(_text) - (size_t)_text_length, format, args);
	va_end(args);
}

static void
wait(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		slSynch();
	}
}

static void
noise_put(uint8_t *to, uint32_t count, bool pcm8b, uint32_t seed)
{
	for (uint32_t i = 0; i < count; i++) {
		seed = (seed * LCG_MUL) + LCG_ADD;

		const int16_t sample = (int16_t)((int32_t)((seed >> 16) & NOISE_MASK) - NOISE_MIDDLE);

		*to++ = (uint8_t)((uint16_t)sample >> 8);
		if (!pcm8b) {
			*to++ = (uint8_t)sample;
		}
	}
}

static uint32_t
end_wait(PCM *pcm)
{
	uint32_t frames = 0;

	while (slPCMStat(pcm) && (frames < END_FRAMES_MAX)) {
		slSynch();
		frames++;
	}
	return frames;
}

/* SaturnRingLib's order, as the record's. */
static void
sound_start(void)
{
	SndIniDt data = { 0 };

	(void)data;
	slSoundOffWait();
	SND_Init(&data);
#ifndef CONTROL_slInitSound
	say("SND_ChgMap %d\n", SND_ChgMap(0));
#endif
	slInitSound(NULL, 0, NULL, 0);
	(void)CDC_CdInit(0, 0, 5, 15);
	(void)SND_SetCdDaLev(7, 7);
	slSoundOnWait();
	wait(30);
}

static void __unused
slot_say(uint32_t slot)
{
	say("slot %lu level %u pitch %04X out %02X\n", (unsigned long)slot, SLOT_WORD(slot, 0x0C) & 0xFF,
	    SLOT_WORD(slot, 0x10), SLOT_WORD(slot, 0x16) >> 8);
}

static void __unused
part_record(void)
{
	static const uint32_t sizes[] = { 0, 0x100, 0x8FF, 0x900, 0x901, 0x1000, 0x2000 };
	static const uint8_t modes[] = { _PCM8Bit, _Stereo, _Stereo | _PCM8Bit };
	static const uint8_t levels[][2] = { { 7, 7 }, { 0, 0 }, { 1, 2 }, { 3, 6 } };
	static const int8_t pans[][2] = { { 0, 0 }, { 15, 31 }, { 1, 2 }, { 16, 8 } };
	PCM pcm = { .level = LEVEL_FULL, .pitch = PITCH_11025 };

	noise_put(_samples, SAMPLES_SIZE / 2, false, 1);
	say("stat %d\n", slPCMStat(&pcm));
	say("on %d\n", slPCMOn(&pcm, _samples, 8192));
	say("stat %d\n", slPCMStat(&pcm));
	wait(3);
	say("stat %d\n", slPCMStat(&pcm));
	wait(13);
	slot_say(0);
	say("end %lu\n", (unsigned long)end_wait(&pcm) + 16);

	say("on %d\n", slPCMOn(&pcm, _samples, 65536));
	wait(16);
	pcm.level = 60;
	pcm.pan = 10;
	(void)slPCMParmChange(&pcm);
	wait(3);
	slot_say(0);
	pcm.level = LEVEL_FULL;
	pcm.pan = -10;
	(void)slPCMParmChange(&pcm);
	wait(3);
	slot_say(0);
	pcm.pan = 0;
	pcm.pitch = PITCH_CHANGED;
	(void)slPCMParmChange(&pcm);
	wait(3);
	slot_say(0);
	(void)slPCMOff(&pcm);
	say("stat %d\n", slPCMStat(&pcm));
	wait(3);
	say("stat %d\n", slPCMStat(&pcm));
	(void)slPCMOff(&pcm);
	(void)slPCMParmChange(&pcm);
	pcm.pitch = PITCH_11025;

	for (uint32_t i = 0; i < (sizeof(sizes) / sizeof(sizes[0])); i++) {
		say("on %d\n", slPCMOn(&pcm, _samples, sizes[i]));
		say("stat %d\n", slPCMStat(&pcm));
		say("end %lu\n", (unsigned long)end_wait(&pcm));
	}
	for (uint32_t i = 0; i < (sizeof(modes) / sizeof(modes[0])); i++) {
		pcm.mode = modes[i];
		say("on %d\n", slPCMOn(&pcm, _samples, 4096));
		wait(16);
		slot_say(0);
		if ((modes[i] & _Stereo) != 0) {
			slot_say(1);
		}
		say("end %lu\n", (unsigned long)end_wait(&pcm) + 16);
	}

	PCM four[4];

	/* Not the record's: a sound some time after another, whose ring the driver has cleared by then. */
	pcm.mode = 0;
	(void)slPCMOn(&pcm, _samples, 4096);
	(void)end_wait(&pcm);
	wait(30);
	(void)slPCMOn(&pcm, _samples, 4096);
	say("again %lu\n", (unsigned long)end_wait(&pcm));

	/* Nor this: another sound of Janus's on slot 0, as a movie's (cpk.c), between two of slPCMOn's and over one. */
	scsp_sound_sample_t other;

	(void)scsp_sound_sample_load(&other, _samples, 256, false);
	(void)scsp_sound_play(0, &other, &(scsp_sound_play_t) { .level = 0 });
	wait(3);
	(void)slPCMOn(&pcm, _samples, 4096);
	say("after another %lu\n", (unsigned long)end_wait(&pcm));
	(void)slPCMOn(&pcm, _samples, 65536);
	wait(16);
	(void)scsp_sound_play(0, &other, &(scsp_sound_play_t) { .level = 0 });
	say("under another %d\n", slPCMStat(&pcm));
	for (uint32_t i = 0; i < 4; i++) {
		four[i] = pcm;
		four[i].channel = (uint8_t)i;
		say("on %d\n", slPCMOn(&four[i], _samples, 65536));
	}
	say("on %d\n", slPCMOn(&four[0], _samples, 65536));
	wait(16);
	slot_say(0);
	slot_say(2);
	for (uint32_t i = 0; i < 4; i++) {
		(void)slPCMOff(&four[i]);
	}
	pcm.channel = 9;
	say("on %d\n", slPCMOn(&pcm, _samples, 65536));
	say("stat %d\n", slPCMStat(&pcm));
	(void)slPCMOff(&pcm);
	say("stat %d\n", slPCMStat(&pcm));

	for (uint32_t i = 0; i < 4; i++) {
		(void)SND_SetCdDaLev(levels[i][0], levels[i][1]);
		wait(10);
		say("cd %02X %02X\n", SLOT_WORD(16, 0x16), SLOT_WORD(17, 0x16));
	}
	(void)SND_SetCdDaLev(7, 7);
	for (uint32_t i = 0; i < 4; i++) {
		(void)SND_SetCdDaPan(pans[i][0], pans[i][1]);
		wait(10);
		say("cd %02X %02X\n", SLOT_WORD(16, 0x16), SLOT_WORD(17, 0x16));
	}
}

/* The four sounds: 16 bits, longer than the feed's ring; stereo; 8 bits; and 16 bits at an odd address. */
static void __unused
part_audio(void)
{
	PCM pcm = { .level = LEVEL_FULL, .pitch = PITCH_44100 };

	noise_put(_samples, 60000, false, 1);
	(void)slPCMOn(&pcm, _samples, 120000);
	(void)end_wait(&pcm);
	wait(30);

	noise_put(_samples, 20000, false, 2);
	noise_put(&_samples[40000], 20000, false, 3);
	pcm.mode = _Stereo;
	(void)slPCMOn(&pcm, _samples, 80000);
	(void)end_wait(&pcm);
	wait(30);

	noise_put(_samples, 12000, true, 4);
	pcm.mode = _PCM8Bit;
	(void)slPCMOn(&pcm, _samples, 12000);
	(void)end_wait(&pcm);
	wait(30);

	noise_put(&_samples[1], 12000, false, 5);
	pcm.mode = 0;
	(void)slPCMOn(&pcm, &_samples[1], 24000);
	(void)end_wait(&pcm);
	wait(30);
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	wait(1);
	(void)fputs("start\n", stdout);
	sound_start();
#if SGL_SOUND_PART == 1
	part_record();
#else
	part_audio();
#endif
	say("end\n");
	(void)fputs(_text, stdout);
	while (true) {
		slSynch();
	}
}
