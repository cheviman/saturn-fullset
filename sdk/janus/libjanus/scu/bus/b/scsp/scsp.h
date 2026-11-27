/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    The sound API (#106): Sebastian Toyos, 23-11-2026. The SH-2's side of Janus's 68000 sound driver
 *    (sdk/sound): it loads the driver into sound RAM and starts the 68000, copies samples after it, and
 *    sends it commands through the mailbox in sound RAM (scsp/sound.h). The SH-2 writes no slot register:
 *    the driver does. A sample longer than a slot reaches plays through a ring (#175, 23-11-2026). A song, a .mid and
 *    its .sf2 that satasset's song format converted, plays on the driver's clock (#107, 25-11-2026).
 *
 *    A program that calls scsp_sound_init() embeds the driver with saturn_add_sound_driver(<program>)
 *    (sdk/cmake/saturn_m68k.cmake); without it the link stops at janus_sound_driver_m68k.
 */

#ifndef _JANUS_SCSP_H_
#define _JANUS_SCSP_H_

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <scsp/sound.h>
#include <scsp/song.h>

__BEGIN_DECLS

/* What the scsp_sound_* calls return: 0, or one of these. */
#define SCSP_SOUND_OK			0
#define SCSP_SOUND_ERROR_NO_ROOM	(-1)	/* the sample doesn't fit in the sound RAM left */
#define SCSP_SOUND_ERROR_ARGUMENT	(-2)	/* a value out of its range, or a sample the call can't take */
#define SCSP_SOUND_ERROR_QUEUE_FULL	(-3)	/* SCSP_SOUND_QUEUE_LENGTH - 1 commands wait already */
#define SCSP_SOUND_ERROR_NOT_LOADED	(-4)	/* scsp_sound_init() was not called */

/* The most samples a slot plays straight from the sample: LSA and LEA are 16-bit counts of samples from SA
 * (ST-077-R2 p. 37). A longer sample plays through a ring that scsp_sound_sample_load() reserves after it, which
 * the driver keeps filling from the sample while the slot plays the ring (scsp/sound.h, #175). */
#define SCSP_SOUND_SAMPLES_MAX		0x10000

/* A sample in sound RAM, as scsp_sound_sample_load() left it. */
typedef struct scsp_sound_sample {
	uint32_t address;	/* byte address in sound RAM, even */
	uint32_t length;	/* in samples */
	bool pcm8b;		/* 8-bit samples; 16-bit if false */
	uint32_t ring;		/* a longer sample than SCSP_SOUND_SAMPLES_MAX: its ring's byte address in sound
				 * RAM (SCSP_SOUND_RING_SAMPLES samples); 0 for a shorter one */
} scsp_sound_sample_t;

/* How a slot plays a sample. */
typedef struct scsp_sound_play {
	int8_t oct;		/* -8 to 7: the octave (ST-077-R2 p. 73) */
	uint16_t fns;		/* 0 to 1023: with oct, the rate is 2^oct * (1024 + fns) / 1024 of the
				 * sample's own; 0 and 0 play it as it was sampled */
	uint8_t level;		/* TL: 0 the loudest, each step about 0.4 dB down (p. 72, Table 4.18) */
	uint8_t pan;		/* DIPAN: 0 the centre, 0x01-0x0F the right (the left down 3 dB a step, 0x0F
				 * none of it), 0x11-0x1F the left (p. 86, Table 4.28) */
	bool loop;		/* loop from loop_start to the end; one pass if false */
	uint32_t loop_start;	/* in samples from the sample's start; with loop, the sample's last sample is
				 * the loop's first again (p. 38: the data at LSA and at LEA are the same) */
} scsp_sound_play_t;

/* Stops the 68000 (SMPC's SNDOFF), sets MEM4MB and MVOL, copies the driver into sound RAM from address 0 and
 * starts the 68000 (SNDON). Every sample loaded before is forgotten: sound RAM after the driver is free again. */
void scsp_sound_init(void);

/* Bytes of sound RAM left for samples. 0 before scsp_sound_init(). */
uint32_t scsp_sound_free_get(void);

/* Copies length samples from data (8-bit: bytes; 16-bit: words, as the SCSP reads them, data 2-aligned)
 * into sound RAM after the driver and what was loaded before, and fills sample. A sample longer than
 * SCSP_SOUND_SAMPLES_MAX takes its ring too, right after it (SCSP_SOUND_RING_SAMPLES samples of its width). A
 * sample that doesn't fit, with its ring, returns SCSP_SOUND_ERROR_NO_ROOM, and nothing is copied or taken. */
int32_t scsp_sound_sample_load(scsp_sound_sample_t *sample, const void *data, uint32_t length, bool pcm8b);

/* Queues a command for the driver: play sample on slot (0 to 31), stop slot, or set slot's level and pan.
 * They return before the driver executes them; SCSP_SOUND_ERROR_QUEUE_FULL if the queue has no room.
 *
 * A sample longer than SCSP_SOUND_SAMPLES_MAX plays through its ring (#175): the driver fills the ring before it
 * keys the slot on (a play of one starts later than a short one's by that copy), and copies the next part into each
 * half of the ring the slot leaves, so the 68000 must copy SCSP_SOUND_RING_BLOCK samples in less time than the slot
 * plays them. On the console one stream (8 bits at 11,025 Hz) played with no jump heard (27-11-2026, #13). //? How
 * far ahead of the slot the 68000's copy keeps there isn't measured, nor two streams or faster rates. A long sample plays on one slot at a time: playing it on another stops it on the first. One pass ends with
 * the sample's last sample, then silence, and the slot keyed off. */
int32_t scsp_sound_play(uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play);
int32_t scsp_sound_stop(uint8_t slot);
int32_t scsp_sound_level_set(uint8_t slot, uint8_t level, uint8_t pan);

/* The CD's audio (#108): the CD block sends a playing audio track's samples straight to the SCSP's external
 * input, with no CPU and no sound RAM (cd_block_cdda_play()); this sets how loud each of its two channels
 * reaches the DAC and where. channel is SCSP_SOUND_CDDA_LEFT or SCSP_SOUND_CDDA_RIGHT; level is EFSDL, 0
 * (nothing) to 7 (0 dB), a step 6 dB (ST-077-R2 p. 86, Table 4.29); pan is EFPAN, as play's pan (p. 87,
 * Table 4.30): SCSP_SOUND_CDDA_PAN_LEFT and SCSP_SOUND_CDDA_PAN_RIGHT put a channel on its own side only. The
 * driver starts with both at 0: the CD is silent until this is called. Queued, as the calls above. */
#define SCSP_SOUND_CDDA_LEFT		0
#define SCSP_SOUND_CDDA_RIGHT		1
#define SCSP_SOUND_CDDA_LEVEL_MAX	7	/* EFSDL 7: 0 dB */
#define SCSP_SOUND_CDDA_PAN_LEFT	0x1F	/* the left at 0 dB, nothing on the right (Table 4.30) */
#define SCSP_SOUND_CDDA_PAN_RIGHT	0x0F	/* the right at 0 dB, nothing on the left (Table 4.30) */
int32_t scsp_sound_cdda_level_set(uint8_t channel, uint8_t level, uint8_t pan);

/* A song (#107): the image satasset's song format writes from a .mid and its .sf2 (saturn_add_asset(<program> <file.mid>
 * FORMAT song SOUNDFONT <file.sf2>), copied into sound RAM, the samples its notes play inside it. The tool resolved
 * every note (its sample, pitch, level, place and voice); the driver keys the voices on and off at the notes' times on
 * the SCSP's timer A, up to a tick (SCSP_SONG_TICK_SAMPLES samples, 5.8 ms) late. One song plays at a time. */
typedef struct scsp_sound_song {
	uint32_t address;	/* byte address in sound RAM, even */
	uint32_t size;		/* bytes */
	uint16_t voices;	/* the slots it plays on at once: voice v on the play's first slot + v */
	uint16_t tracks;	/* the .mid's tracks: bit t of scsp_sound_song_tracks_set()'s mask is track t */
} scsp_sound_song_t;

/* Copies the image (size bytes, 2-aligned, as satasset writes it) into sound RAM after what was loaded before, and
 * fills song. SCSP_SOUND_ERROR_ARGUMENT for an image that is not a song this driver plays (its magic, format, size or
 * voices), SCSP_SOUND_ERROR_NO_ROOM when it doesn't fit: nothing is copied or taken. */
int32_t scsp_sound_song_load(scsp_sound_song_t *song, const void *image, uint32_t size);

/* Queues the song's play on the slots from first_slot up (first_slot + voices at most 32: SCSP_SOUND_ERROR_ARGUMENT
 * otherwise): the song playing stops, and this one starts at the driver's next tick, at the tempo as written and with
 * every track on. With loop it starts over at its end (the .mid's last end of track); without, it stops there. The
 * song's slots are its own while it plays: a PLAY, a STREAM or another command on them cuts its notes. */
int32_t scsp_sound_song_play(const scsp_sound_song_t *song, uint8_t first_slot, bool loop);

/* Queues the song's stop: its sounding notes keyed off (their envelopes release). */
int32_t scsp_sound_song_stop(void);

/* Queues the song's tempo, a factor on its times, 8.8 fixed point: SCSP_SONG_TEMPO_AS_WRITTEN (0x0100) the .mid's own,
 * 0x0200 twice as fast, 0x0080 half; from the driver's next tick on. 0 is SCSP_SOUND_ERROR_ARGUMENT. */
int32_t scsp_sound_song_tempo_set(uint16_t tempo);

/* Queues which tracks are off, a bit each (bit t, the .mid's track t): their sounding notes are keyed off and their
 * notes don't key on until the track is on again; a track turned on plays from its next note. */
int32_t scsp_sound_song_tracks_set(uint32_t off);

/* The commands the driver has executed since scsp_sound_init(), modulo 65536 (the mailbox's DONE). */
uint16_t scsp_sound_done_get(void);

/* Waits until the driver has taken every queued command off the queue. */
void scsp_sound_sync(void);

__END_DECLS

#endif /* !_JANUS_SCSP_H_ */
