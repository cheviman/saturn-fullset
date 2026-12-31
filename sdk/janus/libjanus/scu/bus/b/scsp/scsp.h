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
 *    its .sf2 that satasset's song format converted, plays on the driver's clock (#107, 25-11-2026). A feed plays what
 *    the program writes while it plays (#17, 30-11-2026), by the CPU or by the SCU's DMA (#1070,
 *    26-12-2026). The DSP is stopped by both starts, scsp_sound_init() and scsp_init(), and by scsp_dsp_stop() (#973,
 *    22-12-2026). A long sample takes one more ring for each more slot that plays it at once (#1130,
 *    28-12-2026). A feed's blocks can be shorter than CA's 4,096 samples (#1221, 30-12-2026).
 *
 *    A program that calls scsp_sound_init() embeds the driver with saturn_add_sound_driver(<program>)
 *    (sdk/cmake/saturn_m68k.cmake); without it the link stops at janus_sound_driver_m68k.
 */

#ifndef _JANUS_SCSP_H_
#define _JANUS_SCSP_H_

/// @file
/// @brief The sound API: the SH-2's side of Janus's 68000 sound driver, its samples, songs, feeds and
/// CD audio.
/// A program that calls scsp_sound_init() embeds the driver with saturn_add_sound_driver().

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <scsp/sound.h>
#include <scsp/song.h>
/* libyaul's register API (7895ade4, #496): a slot's words, the common control register, scsp_init() */
#include <scsp/map.h>
#include <scsp/slot.h>
#include <scsp/control.h>
/* The level of the CD's sound, measured by the DSP (#1005) */
#include <scsp/cd_level.h>
/* A DSP program of the program's own (#1019) */
#include <scsp/dsp.h>

__BEGIN_DECLS

/* A program that writes the SCSP's registers itself, with scsp/slot.h and scsp/control.h, or that loads a 68000 program
 * of its own (saturn_add_m68k_program) calls this first, before anything goes into sound memory (#496, from libyaul's
 * 7895ade4): it stops the sound CPU (SMPC's SNDOFF), so the BIOS's driver no longer writes the registers or sound
 * memory, stops the DSP (scsp_dsp_stop(), #973), whose program the BIOS leaves writing 64 KB of sound memory at 0x30000,
 * disables every SCSP interrupt of both CPUs and resets their requests. Not with Janus's sound driver, which
 * scsp_sound_init() starts on the 68000 again. SNDOFF goes out as smpc/smc.h's calls do, which keep it from meeting the
 * INTBACK Janus sends at VBLANK-IN (#556): that field's INTBACK is skipped. //? Measured on the native emulator only
 * (tests/smpc_race). */
/// @brief Stops the sound CPU and the DSP and resets the SCSP's interrupts, for direct register access or a
/// 68000 program of the program's own.
/// @chip SMPC (smpc_smc_sndoff_call), SCSP (DSP program, interrupts and requests)
/// @details Stops the 68000 sound driver (SMPC's SNDOFF) so it no longer writes the SCSP's registers
/// or sound memory, stops the DSP (scsp_dsp_stop()), disables every SCSP interrupt of both CPUs and resets
/// their requests.
/// The BIOS leaves its effects program running in the DSP, with a ring buffer of 64 KB at 0x30000 of sound
/// memory that it writes at every sample, the 68000 stopped or not: what a program loads at 0x30000 to
/// 0x3FFFF without this call turns into noise or silence within a second, and the rest stays right.
/// Call before writing the SCSP's registers directly with scsp/slot.h and scsp/control.h, and before
/// loading anything into sound memory.
/// Not for use with Janus's sound driver, which scsp_sound_init() starts on the 68000 again.
///
/// ### Example
/// @code{.c}
/// scsp_init();
/// @endcode
void scsp_init(void);

/* Stops the SCSP's DSP by clearing its program (MPRO, 128 steps of 4 words, ST-077-R2 p. 32 and 107): no step is left
 * that writes sound memory (#973). scsp_init() and scsp_sound_init() call it after SNDOFF, since the BIOS leaves its
 * effects program running; a program that loads a DSP program of its own (scsp_dsp_program_load(), scsp/dsp.h) calls it to
 * take that one out again. The ring buffer's memory is left as the DSP wrote it. RBL,
 * RBP, COEF and MADRS keep their values, and so does EFREG: //? what the slots' EFSDL plays from it after this isn't
 * measured. */
/// @brief Stops the SCSP's DSP: clears its program, so it no longer writes sound memory.
/// @chip SCSP (DSP program)
/// @details The DSP runs its program at every sample whether the 68000 runs or not. scsp_init() and
/// scsp_sound_init() call this, for the effects program the BIOS leaves running, so a program needs it only
/// to take out a DSP program it loaded itself.
/// It doesn't stop the 68000, and leaves the ring buffer's memory, RBL, RBP, COEF, MADRS and EFREG as they
/// were.
///
/// ### Example
/// @code{.c}
/// scsp_dsp_stop();
/// @endcode
void scsp_dsp_stop(void);

/* What the scsp_sound_* calls return: 0, or one of these. */
/// @brief What the scsp_sound_* calls return when they succeeded (0).
#define SCSP_SOUND_OK			0
/// @brief The sample doesn't fit in the sound RAM left (-1).
#define SCSP_SOUND_ERROR_NO_ROOM	(-1)	/* the sample doesn't fit in the sound RAM left */
/// @brief A value out of its range, or a sample the call can't take (-2).
#define SCSP_SOUND_ERROR_ARGUMENT	(-2)	/* a value out of its range, or a sample the call can't take */
/// @brief The queue has no room: SCSP_SOUND_QUEUE_LENGTH - 1 commands wait already (-3).
#define SCSP_SOUND_ERROR_QUEUE_FULL	(-3)	/* SCSP_SOUND_QUEUE_LENGTH - 1 commands wait already */
/// @brief scsp_sound_init() was not called (-4).
#define SCSP_SOUND_ERROR_NOT_LOADED	(-4)	/* scsp_sound_init() was not called */
/// @brief The driver hasn't cleared the feed's ring yet: ask again (-5).
#define SCSP_SOUND_ERROR_NOT_READY	(-5)	/* the driver hasn't cleared the feed's ring yet: ask again */

/* The most samples a slot plays straight from the sample: LSA and LEA are 16-bit counts of samples from SA
 * (ST-077-R2 p. 37). A longer sample plays through a ring that scsp_sound_sample_take() reserves after it, which
 * the driver keeps filling from the sample while the slot plays the ring (scsp/sound.h, #175). */
/// @brief The most samples a slot plays straight from the sample; a longer one plays through a ring.
#define SCSP_SOUND_SAMPLES_MAX		0x10000

/* A sample in sound RAM, as scsp_sound_sample_load() or scsp_sound_sample_take() left it. */
/// @brief A sample in sound RAM, as scsp_sound_sample_load() or scsp_sound_sample_take() left it.
typedef struct scsp_sound_sample {
	/// @brief The sample's byte address in sound RAM, even.
	uint32_t address;	/* byte address in sound RAM, even */
	/// @brief The sample's length, in samples.
	uint32_t length;	/* in samples */
	/// @brief True when the samples are 8-bit bytes, false when they are 16-bit words.
	bool pcm8b;		/* 8-bit samples; 16-bit if false */
	/// @brief The ring's byte address in sound RAM for a sample longer than a slot reaches;
	/// 0 for a sample of SCSP_SOUND_SAMPLES_MAX samples or fewer.
	uint32_t ring;		/* a longer sample than SCSP_SOUND_SAMPLES_MAX: its ring's byte address in sound
				 * RAM (SCSP_SOUND_RING_SAMPLES samples); 0 for a shorter one */
} scsp_sound_sample_t;

/* How a slot plays a sample. */
/// @brief How a slot plays a sample.
typedef struct scsp_sound_play {
	/// @brief The octave, -8 to 7.
	int8_t oct;		/* -8 to 7: the octave (ST-077-R2 p. 73) */
	/// @brief 0 to 1023: with oct, the rate is 2^oct * (1024 + fns) / 1024 of the sample's own.
	uint16_t fns;		/* 0 to 1023: with oct, the rate is 2^oct * (1024 + fns) / 1024 of the
				 * sample's own; 0 and 0 play it as it was sampled */
	/// @brief TL: 0 the loudest, each step about 0.4 dB down.
	uint8_t level;		/* TL: 0 the loudest, each step about 0.4 dB down (p. 72, Table 4.18) */
	/// @brief DIPAN: 0 the centre, 0x01-0x0F the right, 0x11-0x1F the left.
	uint8_t pan;		/* DIPAN: 0 the centre, 0x01-0x0F the right (the left down 3 dB a step, 0x0F
				 * none of it), 0x11-0x1F the left (p. 86, Table 4.28) */
	/// @brief True to loop from loop_start to the end; false plays one pass.
	bool loop;		/* loop from loop_start to the end; one pass if false */
	/// @brief In samples from the sample's start; with loop, the last sample starts the loop again.
	uint32_t loop_start;	/* in samples from the sample's start; with loop, the sample's last sample is
				 * the loop's first again (p. 38: the data at LSA and at LEA are the same) */
} scsp_sound_play_t;

/* Stops the 68000 (SMPC's SNDOFF) and the DSP (scsp_dsp_stop()), sets MEM4MB and MVOL, copies the driver into sound
 * RAM from address 0 and starts the 68000 (SNDON). Every sample loaded before is forgotten: sound RAM after the driver
 * is free again.
 * First of all, while the driver loaded before still runs, it calls the hook below, if one is set. */
/// @brief Stops the 68000, clears the DSP's program, sets MEM4MB and MVOL, copies the driver into sound
/// RAM
/// and starts it.
/// @chip SCSP (common control, DSP program, sound RAM)
/// @chip SMPC (smpc_smc_sndoff_call, smpc_smc_sndon_call)
/// @details Every sample loaded before is forgotten: sound RAM after the driver is free again.
/// First it calls the hook set with scsp_sound_init_hook_set(), while the driver runs, and unsets it.
///
/// ### Example
/// @code{.c}
/// scsp_sound_init_hook_set(NULL);
/// scsp_sound_init();
/// uint32_t room = scsp_sound_free_get();
/// if (room == 0) {
/// 	return;
/// }
/// @endcode
void scsp_sound_init(void);

/* What keeps sound RAM of its own and writes there by itself, such as a streamed sound's feed (codec/stream.h), is
 * told before scsp_sound_init() takes that sound RAM back, so it stops before samples are loaded over it (#409,
 * Sebastian Toyos, 01-12-2026). One hook at a time; NULL (as at the program's start) for none. The hook may queue
 * commands to the driver, which still runs: it isn't called from an interrupt handler. */
/// @brief Called by scsp_sound_init() before it takes the sound RAM back.
/// A feed (codec/stream.h) uses it to stop before samples are loaded over its ring.
typedef void (*scsp_sound_init_hook_t)(void);

/// @brief Sets the hook scsp_sound_init() calls before it takes the sound RAM back.
/// @param hook The hook to call, or NULL for none.
/// @details One hook at a time; none at the program's start, and none again once scsp_sound_init()
/// called it.
/// The hook may queue commands to the driver, which still runs.
///
/// ### Example
/// @code{.c}
/// void (*hook)(void) = NULL;
/// scsp_sound_init_hook_set(hook);
/// @endcode
void scsp_sound_init_hook_set(scsp_sound_init_hook_t hook);

/* Bytes of sound RAM left for samples. 0 before scsp_sound_init(), and when sound RAM is full. */
/// @brief Returns the bytes of sound RAM left for samples.
/// @return The bytes left: 0 before scsp_sound_init() and when sound RAM is full.
///
/// ### Example
/// @code{.c}
/// uint32_t room = scsp_sound_free_get();
/// if (room == 0) {
/// 	return;
/// }
/// @endcode
uint32_t scsp_sound_free_get(void);

/* Whether scsp_sound_init() loaded the driver: what tells a full sound RAM, whose scsp_sound_free_get() is 0 too,
 * from one with no driver (#388, Sebastian Toyos, 02-12-2026). */
/// @brief Returns whether scsp_sound_init() loaded the driver.
/// @return True when the driver is loaded, false before scsp_sound_init().
/// @details Tells a full sound RAM, whose scsp_sound_free_get() is 0 too, from one with no driver.
///
/// ### Example
/// @code{.c}
/// bool loaded = scsp_sound_loaded();
/// uint32_t room = loaded ? scsp_sound_free_get() : 0;
/// if (room == 0) {
/// 	return;
/// }
/// @endcode
bool scsp_sound_loaded(void);

/* Copies length samples from data (8-bit: bytes; 16-bit: words, as the SCSP reads them, data 2-aligned)
 * into sound RAM after the driver and what was loaded before, and fills sample. A sample longer than
 * SCSP_SOUND_SAMPLES_MAX takes its ring too, right after it (SCSP_SOUND_RING_SAMPLES samples of its width). A
 * sample that doesn't fit, with its ring, returns SCSP_SOUND_ERROR_NO_ROOM, and nothing is copied or taken. */
/// @brief Copies samples into sound RAM after the driver and what was loaded before, and fills sample.
/// @chip SCSP, sound RAM (SOUND_RAM)
/// @param sample Where the address, length, pcm8b and ring of the sample are written.
/// @param data The samples: bytes when pcm8b, 2-aligned words when not.
/// @param length The number of samples to copy.
/// @param pcm8b True for 8-bit samples, false for 16-bit.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_NOT_LOADED, SCSP_SOUND_ERROR_ARGUMENT or
/// SCSP_SOUND_ERROR_NO_ROOM; on the last two nothing is copied or taken.
///
/// ### Example
/// @code{.c}
/// scsp_sound_sample_t sample = { 0 };
/// uint8_t data[2] = { 0x80, 0x00 };
/// int32_t err = scsp_sound_sample_load(&sample, data, 2, true);
/// if (err != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_sound_sample_load(scsp_sound_sample_t *sample, const void *data, uint32_t length, bool pcm8b);

/* The two halves of scsp_sound_sample_load(), for a sample that isn't whole in work RAM (#1020): take its room, then
 * write it by pieces, in any order. Until a piece is written, its place holds what sound RAM had: playing the sample
 * plays that. It may be played and written at once:
 * - A sample of SCSP_SOUND_SAMPLES_MAX samples or fewer plays from its own place, so a piece is heard if it is there
 *   before the slot reaches it.
 * - A longer one plays through its ring, which the driver fills from the sample a block of SCSP_SOUND_RING_BLOCK
 *   samples at a time: the first two at the play, and each one after them when the slot enters the block before it. So
 *   the first two blocks have to be there when it is played, and block n before the slot enters block n - 1; a piece
 *   written while the slot is SCSP_SOUND_RING_LEA samples (two blocks) or more behind it is always in time. One
 *   written later is heard only when the sample is played again, or its loop comes back to it.
 * The ring is the driver's alone: scsp_sound_sample_write() has no way to write in it, and a program must not. */
/// @brief Takes a sample's room in sound RAM, with its ring if it is long, and fills sample; copies nothing.
/// @chip SCSP, sound RAM (SOUND_RAM)
/// @param sample Where the address, length, pcm8b and ring of the sample are written.
/// @param length The number of samples of the whole sample.
/// @param pcm8b True for 8-bit samples, false for 16-bit.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_NOT_LOADED, SCSP_SOUND_ERROR_ARGUMENT or
/// SCSP_SOUND_ERROR_NO_ROOM; on the last two nothing is taken.
/// @details The room is the one scsp_sound_sample_load() takes. scsp_sound_sample_write() puts the samples
/// there. Until then it holds what sound RAM had, and that is what the sample plays.
///
/// ### Example
/// @code{.c}
/// scsp_sound_sample_t sample = { 0 };
/// uint8_t piece[2] = { 0x80, 0x00 };
/// int32_t err = scsp_sound_sample_take(&sample, 4, true);
/// for (uint32_t at = 0; err == SCSP_SOUND_OK && at < sample.length; at += 2) {
/// 	err = scsp_sound_sample_write(&sample, at, piece, 2);
/// }
/// @endcode
int32_t scsp_sound_sample_take(scsp_sound_sample_t *sample, uint32_t length, bool pcm8b);
/// @brief Copies a piece of a sample into the room scsp_sound_sample_take() took.
/// @chip SCSP, sound RAM (SOUND_RAM)
/// @param sample The sample scsp_sound_sample_take() left.
/// @param offset Where in the sample the piece goes, in samples from its first.
/// @param data The piece: bytes when the sample is pcm8b, 2-aligned words when not.
/// @param length The number of samples to copy.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_NOT_LOADED or SCSP_SOUND_ERROR_ARGUMENT, also for a piece
/// that goes past the sample's end and for a sample scsp_sound_init() has forgotten; then nothing is written.
/// @details The pieces go in any order, and an 8-bit one may begin and end at an odd sample. A long sample
/// that plays meanwhile needs its first two blocks of SCSP_SOUND_RING_BLOCK samples at the play, and each
/// piece after them SCSP_SOUND_RING_LEA samples before the slot gets there.
///
/// ### Example
/// @code{.c}
/// scsp_sound_sample_t sample = { 0 };
/// uint16_t piece[2] = { 0x8000, 0x7FFF };
/// if (scsp_sound_sample_take(&sample, 4, false) == SCSP_SOUND_OK) {
/// 	scsp_sound_sample_write(&sample, 2, piece, 2);
/// 	scsp_sound_sample_write(&sample, 0, piece, 2);
/// }
/// @endcode
int32_t scsp_sound_sample_write(const scsp_sound_sample_t *sample, uint32_t offset, const void *data,
    uint32_t length);

/* One more ring for a long sample (#1130), so that it plays on one more slot at once: the driver streams one slot from
 * each ring. Only the ring's room is taken (SCSP_SOUND_RING_SAMPLES samples of the sample's width, rounded up to 4
 * bytes: 8,196 for 8-bit, 16,388 for 16-bit); the data stays where it is, shared. Nothing gives sound RAM back but
 * scsp_sound_init(), which forgets the data and every ring, so take each ring once and keep it: a program asks for as
 * many as the slots it will play the sample on at once.
 *
 * Each slot that streams is 68000 time: the driver refills each ring behind its slot. Measured on the native emulator
 * (tests/sound_rings, #1130, #1136), from the slot entering a block to the other one being written: 15 ms (8 bits) and
 * 17 ms (16 bits) with one stream; 25 and 31 ms with three that enter theirs together. A block lasts 93 ms at 44.1 kHz,
 * 46 at 88.2 and 23 at 176.4. Three at 88.2 kHz arrive, and one at 176.4 does; three at 176.4 kHz don't, and the slots
 * play what their rings held before. So keep the rates of the long samples that sound at once to about three of 88.2
 * kHz between them. //? The console isn't measured. */
/// @brief Takes one more ring for a sample longer than SCSP_SOUND_SAMPLES_MAX, so it plays on one more slot.
/// @chip SCSP, sound RAM (SOUND_RAM)
/// @param other Where the sample with its new ring is written: the same data, address, length and width.
/// @param sample A long sample, as scsp_sound_sample_load(), scsp_sound_sample_take() or this call left it.
/// @return SCSP_SOUND_OK; SCSP_SOUND_ERROR_NOT_LOADED; SCSP_SOUND_ERROR_ARGUMENT for a sample of
/// SCSP_SOUND_SAMPLES_MAX samples or fewer (it plays on several slots as it is), one with no ring or one
/// scsp_sound_init() has forgotten; SCSP_SOUND_ERROR_NO_ROOM when the ring doesn't fit. But for SCSP_SOUND_OK,
/// nothing is taken and other is as it was.
/// @details Play sample on one slot and other on another; each has its own pitch, level, place and loop.
/// scsp_sound_sample_write() on either writes the data they share. Copying the struct alone doesn't do this: the
/// copy has the same ring, and playing it stops the first slot.
///
/// ### Example
/// @code{.c}
/// static uint8_t engine[SCSP_SOUND_SAMPLES_MAX + 1];
/// scsp_sound_sample_t mine = { 0 };
/// scsp_sound_sample_t rival = { 0 };
/// if (scsp_sound_sample_load(&mine, engine, sizeof(engine), true) == SCSP_SOUND_OK &&
///     scsp_sound_sample_ring_take(&rival, &mine) == SCSP_SOUND_OK) {
/// 	const scsp_sound_play_t low = { .loop = true };
/// 	const scsp_sound_play_t high = { .oct = 0, .fns = 512, .loop = true };
/// 	scsp_sound_play(0, &mine, &low);
/// 	scsp_sound_play(1, &rival, &high);
/// }
/// @endcode
int32_t scsp_sound_sample_ring_take(scsp_sound_sample_t *other, const scsp_sound_sample_t *sample);

/* Queues a command for the driver: play sample on slot (0 to 31), stop slot, or set slot's level and pan.
 * They return before the driver executes them; SCSP_SOUND_ERROR_QUEUE_FULL if the queue has no room.
 *
 * A sample longer than SCSP_SOUND_SAMPLES_MAX plays through its ring (#175): the driver fills the ring before it
 * keys the slot on (a play of one starts later than a short one's by that copy), and copies the next part into each
 * half of the ring the slot leaves, so the 68000 must copy SCSP_SOUND_RING_BLOCK samples in less time than the slot
 * plays them. On the console one stream (8 bits at 11,025 Hz) played with no jump heard (27-11-2026, #13). //? How
 * far ahead of the slot the 68000's copy keeps there isn't measured, nor two streams or faster rates; the native
 * emulator's figures are with scsp_sound_sample_ring_take() below. A long sample
 * plays on one slot at a time: playing it on another stops it on the first, and the call says SCSP_SOUND_OK.
 * scsp_sound_sample_ring_take() gives it a ring for each more slot. One pass ends with the sample's last sample, then
 * silence, and the slot keyed off. */
/// @brief Queues the play of sample on slot; it returns before the driver executes it.
/// @param slot The slot to play on, 0 to 31.
/// @param sample The sample scsp_sound_sample_load() or scsp_sound_sample_take() left.
/// @param play The octave, fns, level, pan, loop and loop_start.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED.
/// @details A sample longer than SCSP_SOUND_SAMPLES_MAX plays through its ring, on one slot at a time: playing it
/// on another stops it on the first. To play it on several at once, take a ring for each with
/// scsp_sound_sample_ring_take().
///
/// ### Example
/// @code{.c}
/// scsp_sound_sample_t sample = { 0 };
/// scsp_sound_play_t play = { 0 };
/// uint8_t data[2] = { 0x80, 0x00 };
/// scsp_sound_sample_load(&sample, data, 2, true);
/// int32_t err = scsp_sound_play(0, &sample, &play);
/// @endcode
int32_t scsp_sound_play(uint8_t slot, const scsp_sound_sample_t *sample, const scsp_sound_play_t *play);
/// @brief Queues the stop of slot; it returns before the driver executes it.
/// @param slot The slot to stop, 0 to 31.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// int32_t err = scsp_sound_stop(0);
/// if (err == SCSP_SOUND_ERROR_QUEUE_FULL) {
/// 	err = scsp_sound_stop(0);
/// }
/// @endcode
int32_t scsp_sound_stop(uint8_t slot);
/// @brief Queues the level and pan of slot; it returns before the driver executes it.
/// @param slot The slot, 0 to 31.
/// @param level TL: 0 the loudest, each step about 0.4 dB down.
/// @param pan DIPAN: 0 the centre, 0x01-0x0F the right, 0x11-0x1F the left.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// uint8_t slot = 0;
/// int32_t err = scsp_sound_level_set(slot, 0, 0x1F);
/// if (err != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_sound_level_set(uint8_t slot, uint8_t level, uint8_t pan);

/* The pitch of a slot while it plays (#999): its OCT and FNS alone change, so the sample goes on from where it is, faster
 * or slower, and nothing is keyed. The next scsp_sound_play() on the slot sets its own.
 *
 * Several changes at once: scsp_sound_changes_set() sends up to SCSP_SOUND_CHANGES_MAX (4) of them in one command, so the
 * 32 slots' in 8 of the 15 the queue holds, all of them or none. It is what a program that moves many voices every frame
 * calls, once a frame. The driver takes a command in a few samples' time, so the queue is empty again by the next frame;
 * if it isn't (a long sample's play copies its ring first), the call returns SCSP_SOUND_ERROR_QUEUE_FULL and queues
 * nothing: keep going, and send the values of the next frame then, not the old ones. A slide loses a step so, and never
 * falls behind. Only the last of a slot's changes in a frame is heard: send one a slot.
 *
 * The two slots of a stereo sound are changed one right after the other, not in the same sample. Keep them in one call, side
 * by side: //? how many samples apart the 68000 of the console writes them isn't measured, and what they are apart stays
 * between the two until they are played again. A long sample's ring (SCSP_SOUND_SAMPLES_MAX) is refilled at the pace the
 * slot plays it: a higher pitch leaves the 68000 less time, as a play at that pitch does. A song's voices are the song's:
 * its next event sets the slot again. */
/// @brief One slot's change for scsp_sound_changes_set().
typedef struct scsp_sound_change {
	/// @brief The slot, 0 to 31.
	uint8_t slot;
	/// @brief True to change the pitch: oct and fns.
	bool pitch;
	/// @brief True to change the level and place: level and pan.
	bool place;
	/// @brief The octave, -8 to 7, as scsp_sound_play_t's.
	int8_t oct;
	/// @brief The frequency number, 0 to 1023, as scsp_sound_play_t's.
	uint16_t fns;
	/// @brief TL: 0 the loudest, each step about 0.4 dB down.
	uint8_t level;
	/// @brief DIPAN: 0 the centre, 0x01-0x0F the right, 0x11-0x1F the left.
	uint8_t pan;
} scsp_sound_change_t;

/// @brief Queues the pitch of slot, while it plays: the sample goes on from where it is. It returns before the
/// driver executes it.
/// @param slot The slot, 0 to 31.
/// @param oct The octave, -8 to 7.
/// @param fns The frequency number, 0 to 1023: with oct, the rate is 2^oct * (1024 + fns) / 1024 of the sample's own.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// uint8_t slot = 0;
/// uint16_t fns = 512; // a fifth up
/// int32_t err = scsp_sound_pitch_set(slot, 0, fns);
/// if (err != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_sound_pitch_set(uint8_t slot, int8_t oct, uint16_t fns);
/// @brief Queues the changes of several slots, all of them or none: a frame's slides and levels in one call. It
/// returns before the driver executes them.
/// @param changes The changes, each its slot's pitch, its level and place, or both.
/// @param count How many: SCSP_SOUND_CHANGES_MAX go in each command, and the queue holds 15.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED. But for SCSP_SOUND_OK, nothing was queued.
/// @details With the queue full, send the next frame's values then, not these again.
///
/// ### Example
/// @code{.c}
/// scsp_sound_change_t changes[2] = {
/// 	{ .slot = 0, .pitch = true, .oct = 0, .fns = 100 },
/// 	{ .slot = 1, .pitch = true, .oct = -1, .fns = 0, .place = true, .level = 16, .pan = 0 }
/// };
/// int32_t err = scsp_sound_changes_set(changes, 2);
/// if (err == SCSP_SOUND_ERROR_QUEUE_FULL) {
/// 	return; // the next frame's go instead
/// }
/// @endcode
int32_t scsp_sound_changes_set(const scsp_sound_change_t *changes, uint32_t count);

/* Several slots started at the same sample (#1064): the parts of one sound, each on its own slot, so that each can be
 * stopped or changed by itself. Played with a scsp_sound_play() each, they start some samples apart, the time the driver
 * takes with each command (6 or 7 samples at 32 kHz between one and the next in the native emulator), and related waves then
 * don't add up to the sound they were made from. Here the driver gives every slot its registers first and starts them all with
 * one KYONEX (ST-077-R2 p. 35), as it does a stereo feed's two.
 *
 * What to expect:
 * - All of the group is queued, or none of it. It takes count + 1 of the queue's 15 commands, so SCSP_SOUND_TOGETHER_MAX (14)
 *   slots at most.
 * - A slot of the group that plays is keyed off first, as scsp_sound_play() does, and is silent until the group starts: the
 *   driver's time with the slots after it.
 * - Nothing else starts, stops or restarts a slot of the group before the group does, nor the group another slot: neither a
 *   song, nor a feed, nor a command queued before or after it.
 * - The parts may have different pitches, levels, places and loops. They start together: with different pitches they
 *   part from there.
 * - A sample longer than SCSP_SOUND_SAMPLES_MAX may be a part. The driver fills the first block of its ring before the
 *   group starts, so the whole group starts that much later. Two parts can't be the same long sample with the same
 *   ring: scsp_sound_sample_ring_take() makes the second.
 * - The same sample, if it isn't long, may be several parts, on a slot each. */
/// @brief The slots one scsp_sound_play_together() starts at most: 14, the queue's 15 commands less its own.
#define SCSP_SOUND_TOGETHER_MAX		(SCSP_SOUND_QUEUE_LENGTH - 2)

/// @brief One slot's part of a sound for scsp_sound_play_together().
typedef struct scsp_sound_part {
	/// @brief The slot, 0 to 31.
	uint8_t slot;
	/// @brief The sample it plays, as scsp_sound_play()'s.
	const scsp_sound_sample_t *sample;
	/// @brief How it plays it, as scsp_sound_play()'s.
	scsp_sound_play_t play;
} scsp_sound_part_t;

/// @brief Queues the play of several slots that start at the same sample, all of them or none. It returns before the
/// driver executes it.
/// @param parts The slots, each with its sample and how it plays it. No slot twice, nor a sample longer than
/// SCSP_SOUND_SAMPLES_MAX twice with one ring (scsp_sound_sample_ring_take()).
/// @param count How many, 1 to SCSP_SOUND_TOGETHER_MAX.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED. But for SCSP_SOUND_OK, nothing was queued.
/// @details It takes count + 1 of the 15 commands the queue holds. A slot that plays is keyed off first, as with
/// scsp_sound_play(), and is silent until the group starts.
///
/// ### Example
/// @code{.c}
/// int16_t low[2] = { 0, 1000 };
/// int16_t high[2] = { 0, -1000 };
/// scsp_sound_sample_t samples[2] = { 0 };
/// scsp_sound_sample_load(&samples[0], low, 2, false);
/// scsp_sound_sample_load(&samples[1], high, 2, false);
/// scsp_sound_part_t parts[2] = {
/// 	{ .slot = 0, .sample = &samples[0] },
/// 	{ .slot = 1, .sample = &samples[1], .play = { .level = 16 } }
/// };
/// int32_t err = scsp_sound_play_together(parts, 2);
/// if (err != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_sound_play_together(const scsp_sound_part_t *parts, uint32_t count);

/* The queue has one writer (#935, 24-12-2026): an interrupt handler that queued a command in the middle of the
 * program's would take the same entry. So a handler asks this first, and with true leaves its command for the next
 * interrupt; with false the program isn't in one, and doesn't go on until the handler ends. */
/// @brief Whether the program is in the middle of queueing a command: for an interrupt handler that would queue one.
/// @return true, and the handler must leave its command for another interrupt; or false, and it may queue it.
///
/// ### Example
/// @code{.c}
/// // In the vertical blank's handler
/// if (!scsp_sound_queueing()) {
/// 	scsp_sound_stop(0);
/// }
/// @endcode
bool scsp_sound_queueing(void);

/* The CD's audio (#108): the CD block sends a playing audio track's samples straight to the SCSP's external
 * input, with no CPU and no sound RAM (cd_block_cdda_play()); this sets how loud each of its two channels
 * reaches the DAC and where. channel is SCSP_SOUND_CDDA_LEFT or SCSP_SOUND_CDDA_RIGHT; level is EFSDL, 0
 * (nothing) to 7 (0 dB), a step 6 dB (ST-077-R2 p. 86, Table 4.29); pan is EFPAN, as play's pan (p. 87,
 * Table 4.30): SCSP_SOUND_CDDA_PAN_LEFT and SCSP_SOUND_CDDA_PAN_RIGHT put a channel on its own side only. The
 * driver starts with both at 0: the CD is silent until this is called. Queued, as the calls above. */
/// @brief The CD's left audio channel, for scsp_sound_cdda_level_set().
#define SCSP_SOUND_CDDA_LEFT		0
/// @brief The CD audio's right channel (channel value 1 for scsp_sound_cdda_level_set()).
#define SCSP_SOUND_CDDA_RIGHT		1
/// @brief The loudest CD audio level: EFSDL 7, 0 dB (ST-077-R2 p. 86, Table 4.29).
#define SCSP_SOUND_CDDA_LEVEL_MAX	7	/* EFSDL 7: 0 dB */
/// @brief CD audio pan that puts a channel on the left only, 0 dB, nothing on the right.
#define SCSP_SOUND_CDDA_PAN_LEFT	0x1F	/* the left at 0 dB, nothing on the right (Table 4.30) */
/// @brief CD audio pan that puts a channel on the right only, 0 dB, nothing on the left.
#define SCSP_SOUND_CDDA_PAN_RIGHT	0x0F	/* the right at 0 dB, nothing on the left (Table 4.30) */
/// @brief Sets the level and pan of one CD audio channel.
/// @chip SCSP, through the driver's mailbox (EXTS0 left, EXTS1 right).
/// @param channel SCSP_SOUND_CDDA_LEFT or SCSP_SOUND_CDDA_RIGHT.
/// @param level EFSDL, 0 (silent) to 7 (0 dB), a step 6 dB.
/// @param pan EFPAN, as scsp_sound_play_t's pan field.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, 7, 0);
/// @endcode
int32_t scsp_sound_cdda_level_set(uint8_t channel, uint8_t level, uint8_t pan);

/* A song (#107): the image satasset's song format writes from a .mid and its .sf2 (saturn_add_asset(<program> <file.mid>
 * FORMAT song SOUNDFONT <file.sf2>), or from a tracker's module (<file.xm> FORMAT song, #707), copied into sound RAM,
 * the samples its notes play inside it. The tool resolved
 * every note (its sample, pitch, level, place and voice); the driver keys the voices on and off at the notes' times on
 * the SCSP's timer A, up to a tick (SCSP_SONG_TICK_SAMPLES samples, 5.8 ms) late. One song plays at a time. */
/// @brief A loaded song: its address and size in sound RAM, its voices and tracks.
typedef struct scsp_sound_song {
	/// @brief Byte address of the song in sound RAM, even.
	uint32_t address;	/* byte address in sound RAM, even */
	/// @brief Size of the song image in sound RAM, in bytes.
	uint32_t size;		/* bytes */
	/// @brief Number of voices the song plays on at once.
	uint16_t voices;	/* the slots it plays on at once: voice v on the play's first slot + v */
	/// @brief Number of tracks in the .mid, or channels in the module; bit t of scsp_sound_song_tracks_set()'s mask is
	/// track t.
	uint16_t tracks;	/* the .mid's tracks, or the module's channels: bit t of
				 * scsp_sound_song_tracks_set()'s mask is track t */
} scsp_sound_song_t;

/* Copies the image (size bytes, 2-aligned, as satasset writes it) into sound RAM after what was loaded before, and
 * fills song. SCSP_SOUND_ERROR_ARGUMENT for an image that is not a song this driver plays (its magic, format, size or
 * voices), SCSP_SOUND_ERROR_NO_ROOM when it doesn't fit: nothing is copied or taken. */
/// @brief Copies a song image into sound RAM and fills the song struct.
/// @chip SCSP (sound RAM).
/// @param song Filled with the song's address, size, voices and tracks.
/// @param image The song image as satasset writes it, 2-aligned.
/// @param size Size of the image in bytes, 2-aligned.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_NO_ROOM or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// scsp_sound_song_t song;
/// const uint16_t image[4] = { 0 };
/// int32_t r = scsp_sound_song_load(&song, image, sizeof(image));
/// @endcode
int32_t scsp_sound_song_load(scsp_sound_song_t *song, const void *image, uint32_t size);

/* Queues the song's play on the slots from first_slot up (first_slot + voices at most 32: SCSP_SOUND_ERROR_ARGUMENT
 * otherwise): the song playing stops, and this one starts at the driver's next tick, at the tempo as written and with
 * every track on. With loop it starts over at its end (the .mid's last end of track); without, it stops there. The
 * song's slots are its own while it plays: a PLAY, a STREAM or another command on them cuts its notes. */
/// @brief Queues the song's play on the slots from first_slot up.
/// @chip SCSP, through the driver's mailbox.
/// @param song A song loaded by scsp_sound_song_load().
/// @param first_slot First slot; first_slot + voices must not exceed 32.
/// @param loop true to restart at the end, false to stop there.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// scsp_sound_song_t song = { 0 };
/// int32_t r = scsp_sound_song_play(&song, 0, false);
/// @endcode
int32_t scsp_sound_song_play(const scsp_sound_song_t *song, uint8_t first_slot, bool loop);

/* Queues the song's stop: its sounding notes keyed off (their envelopes release). */
/// @brief Queues the song's stop: its sounding notes are keyed off.
/// @chip SCSP, through the driver's mailbox.
/// @return SCSP_SOUND_OK or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_song_stop();
/// @endcode
int32_t scsp_sound_song_stop(void);

/* Queues the song's tempo, a factor on its times, 8.8 fixed point: SCSP_SONG_TEMPO_AS_WRITTEN (0x0100) the .mid's own,
 * 0x0200 twice as fast, 0x0080 half; from the driver's next tick on. 0 is SCSP_SOUND_ERROR_ARGUMENT. */
/// @brief Queues the song's tempo, a factor on its times in 8.8 fixed point.
/// @chip SCSP, through the driver's mailbox.
/// @param tempo 0x0100 as written, 0x0200 twice as fast, 0x0080 half; must not be 0.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_song_tempo_set(0x0100);
/// @endcode
int32_t scsp_sound_song_tempo_set(uint16_t tempo);

/* Queues which tracks are off, a bit each (bit t, the .mid's track t): their sounding notes are keyed off and their
 * notes don't key on until the track is on again; a track turned on plays from its next note. */
/// @brief Queues which tracks are off, a bit each (bit t is track t).
/// @chip SCSP, through the driver's mailbox.
/// @param off Bitmask of tracks to turn off.
/// @return SCSP_SOUND_OK or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_song_tracks_set(0);
/// @endcode
int32_t scsp_sound_song_tracks_set(uint32_t off);

/* A feed (#17): 16-bit sound, mono or stereo, that the program writes while it plays, for a sound that is never whole
 * in sound RAM (codec/stream.h plays one from the disc). Each channel has a ring of blocks of SCSP_SOUND_RING_BLOCK
 * samples and its slot; a stereo feed's two slots start at the same sample. The driver clears each block its slot has
 * played, so what isn't written in time is silence and never what played a lap before, even while the SH-2 does
 * nothing (scsp/sound.h has how the two share the ring). What comes late is played after the silence: nothing is lost
 * or heard twice.
 *
 * A play is: scsp_sound_feed_open(); scsp_sound_feed_write() until enough is ahead; scsp_sound_feed_start(), once the
 * driver has cleared the ring (some 10 ms a channel for 8 blocks, while the SH-2 does other things); and from there
 * on, scsp_sound_feed_write() more often than the sound runs out.
 *
 * Cost. Sound RAM: a channel takes SCSP_SOUND_FEED_PART_SIZE(blocks), 8,192 bytes a block and 12 more: 8 blocks of
 * stereo are 128 KB. How long the program may not write without a silence, from a full ring: blocks - 3 whole blocks,
 * 464 ms with 8 of them at 44.1 kHz (the block the slot is in, the one after it and the one being cleared can't be
 * counted on). The SH-2's time is in the calls below, at 26.8 MHz: in all 0.64 us a sample written, 5.6% of an SH-2
 * for 44.1 kHz stereo. The 68000 clears a block a channel, 256 samples at each pass of its loop.
 *
 * A short sound needs less than 4 blocks of 4,096 samples, 32 KB a channel: scsp_sound_feed_short_alloc() takes blocks
 * of 256 samples up (#1221). 7 blocks of 512 are 7,180 bytes a channel: at 11,025 Hz 325 ms of ring, of which 4 blocks,
 * 185 ms, may go by with nothing written. The driver follows such a feed by time (scsp/sound.h), so:
 * - a block lasts at least 512 output samples, 11.6 ms: scsp_sound_feed_start() refuses a faster pitch. Blocks of 512
 *   take up to 44.1 kHz;
 * - under OCT 0, the bits of FNS that the pitch's shift may drop are played as 0: up to 1.7 cents low at OCT -1, 5 at
 *   -2, 12 at -3 (none at 44100, 22050 or 11025 Hz, whose FNS is 0);
 * - a change of the slot's pitch (scsp_sound_change()) has to keep the block's 512 samples, and costs the driver's place
 *   up to 256 output samples each time: for a sound that changes pitch every frame, keep the 4,096;
 * - the count's margin is a pass of the driver's loop under 256 samples. //? With many feeds and streams at once it
 *   isn't measured. */
/// @brief The most channels a feed can have: 2 (stereo).
#define SCSP_SOUND_FEED_CHANNELS_MAX	2
/* Where a stereo feed's two channels go: each on its own side only (DIPAN, ST-077-R2 p. 86, Table 4.28). */
/// @brief Feed pan that puts a channel on the left only (DIPAN 0x1F).
#define SCSP_SOUND_FEED_PAN_LEFT	0x1F
/// @brief Feed pan that puts a channel on the right only (DIPAN 0x0F).
#define SCSP_SOUND_FEED_PAN_RIGHT	0x0F

/// @brief A feed: its sound RAM, slots, ring position and underrun counts.
typedef struct scsp_sound_feed {
	/// @brief Byte address in sound RAM of the first channel's part.
	uint32_t address;	/* the first channel's part, its byte address in sound RAM; the second's is after it */
	/// @brief The most channels the feed was allocated for, 1 or 2.
	uint8_t channels_max;
	/// @brief Number of ring blocks per channel, 4 to 15.
	uint8_t blocks;
	/// @brief Samples a block: SCSP_SOUND_RING_BLOCK, or a short one's.
	uint16_t block_samples;
	/* The play's: its slots, from this one up, and how many. */
	/// @brief First slot the feed plays on.
	uint8_t slot;
	/// @brief Number of channels in the current play.
	uint8_t channels;
	/// @brief Whether the feed's FEED_OPEN commands have been queued.
	bool open;		/* its FEED_OPEN commands are queued */
	/// @brief Whether the feed's FEED_START has been queued.
	bool playing;		/* and its FEED_START */
	/// @brief The play's number; the driver gives it back once it has opened the feed.
	uint16_t turn;		/* the play's number, which the driver gives back once it has opened the feed */
	/* Where the next sample goes: its block, from the play's first and modulo 65536, that block's place in the ring,
	 * and the samples in it already. */
	/// @brief The next sample's block number, from the play's first, modulo 65536.
	uint16_t block;
	/// @brief The current block's place in the ring.
	uint16_t ring_block;
	/// @brief Samples already written in the current block.
	uint16_t offset;
	/// @brief Whether the feed ran out of sound and nothing has been written since.
	bool silent;		/* it ran out, and nothing was written since */
	/// @brief Whether its samples are the SCSP's PCM8B, a byte each: scsp_sound_feed_pcm8_alloc() (#1265).
	bool pcm8b;
	/* How many times this play ran out of sound, and the blocks that had some silence in them, or were all of it,
	 * because of that. They are counted when the program comes to write (scsp_sound_feed_room_get() or _write()). */
	/// @brief How many times this play ran out of sound (underruns).
	uint32_t underruns;
	/// @brief How many blocks had some silence in them, or were all silence, from underruns.
	uint32_t silent_blocks;
	/// @brief Whether the SCU's DMA writes the samples where it can: scsp_sound_feed_dma_set().
	bool dma;
	/// @brief How many of the play's samples the DMA wrote, of the first channel; the CPU wrote its others.
	uint32_t dma_samples;
} scsp_sound_feed_t;

/* Takes a feed's sound RAM, after what was loaded before: channels is the most its sounds have, 1 or 2, and blocks
 * SCSP_SOUND_FEED_BLOCKS_MIN to _MAX (4 to 15). SCSP_SOUND_ERROR_NO_ROOM when it doesn't fit. scsp_sound_init()
 * forgets it, as it does the samples. */
/// @brief Takes a feed's sound RAM after what was loaded before.
/// @param feed Receives the initialised feed structure.
/// @param channels Maximum channels for the feed, 1 or 2.
/// @param blocks Number of ring blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_NO_ROOM, or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// int32_t err = scsp_sound_feed_alloc(&feed, 2, 8);
/// @endcode
int32_t scsp_sound_feed_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks);

/// @brief scsp_sound_feed_alloc() with blocks of fewer than 4,096 samples, for a small ring (#1221).
/// @details Sound RAM: SCSP_SOUND_FEED_SHORT_PART_SIZE(blocks, samples) a channel. What it asks of the pitch is above.
/// The feed is used as any other; scsp_sound_feed_entered_get() counts its blocks.
/// @param feed Receives the initialised feed structure.
/// @param channels Maximum channels for the feed, 1 or 2.
/// @param blocks Number of ring blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX.
/// @param samples Samples a block: a multiple of SCSP_SOUND_FEED_BLOCK_MIN up to SCSP_SOUND_RING_BLOCK.
/// @return As scsp_sound_feed_alloc().
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t voice;
/// int32_t err = scsp_sound_feed_short_alloc(&voice, 1, 7, 512); // 7,180 bytes of sound RAM
/// @endcode
int32_t scsp_sound_feed_short_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks, uint16_t samples);

/// @brief scsp_sound_feed_alloc() for samples of 8 bits (PCM8B, two's complement, ST-077-R2 p. 37), written by
/// scsp_sound_feed_pcm8_write() (#1265).
/// @details Half the sound RAM: a channel takes SCSP_SOUND_FEED_PCM8_PART_SIZE(blocks), 4,096 bytes a block and 12 more.
/// A sample is the slot's 16 bits with the low ones 0, so its noise is 48 dB further up than a 16-bit sample's
/// (#1160 measured it for effects). Everything else is scsp_sound_feed_alloc()'s, scsp_sound_feed_write() aside.
/// @param feed Receives the initialised feed structure.
/// @param channels Maximum channels for the feed, 1 or 2.
/// @param blocks Number of ring blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX.
/// @return As scsp_sound_feed_alloc().
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t music;
/// int32_t err = scsp_sound_feed_pcm8_alloc(&music, 2, 8); // 65,560 bytes of sound RAM
/// @endcode
int32_t scsp_sound_feed_pcm8_alloc(scsp_sound_feed_t *feed, uint8_t channels, uint8_t blocks);

/* Begins a play of channels channels on the slots from slot up: what they played stops, and the driver clears the
 * ring. Queued, a command a channel (some 20 us each); after an error the feed isn't open, and this may be called
 * again. A slot is the feed's until scsp_sound_feed_stop(): a play of anything else on it takes it away. */
/// @brief Begins a play of channels channels on the slots from slot up.
/// @param feed An allocated feed.
/// @param slot First slot for the play.
/// @param channels Number of channels, 1 to feed->channels_max.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 2, 8);
/// int32_t err = scsp_sound_feed_open(&feed, 0, 2);
/// @endcode
int32_t scsp_sound_feed_open(scsp_sound_feed_t *feed, uint8_t slot, uint8_t channels);

/* How many samples a channel can take now (some 10 us): 0 until the driver opens the feed. */
/// @brief How many samples a channel can take now.
/// @param feed An open feed.
/// @return Samples of room left, or 0 until the driver opens the feed.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 1, 8);
/// scsp_sound_feed_open(&feed, 0, 1);
/// uint32_t room = scsp_sound_feed_room_get(&feed);
/// @endcode
uint32_t scsp_sound_feed_room_get(scsp_sound_feed_t *feed);

/* Copies count samples of each channel (samples[0] the left or only one, samples[1] the right, each 2-aligned) after
 * the ones before. Returns how many it took, less than count when there is no more room. 0.64 us a sample, 0.2 more
 * when samples isn't 4-aligned where the ring is. */
/// @brief Copies samples of each channel into the feed's ring.
/// @param feed An open feed.
/// @param samples Array of per-channel sample pointers, 2-aligned.
/// @param count Number of samples to write per channel.
/// @return How many samples were written, less than count when there is no room.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 1, 8);
/// scsp_sound_feed_open(&feed, 0, 1);
/// int16_t left[256] = {0};
/// const int16_t *chans[1] = { left };
/// uint32_t took = scsp_sound_feed_write(&feed, chans, 256);
/// @endcode
uint32_t scsp_sound_feed_write(scsp_sound_feed_t *feed, const int16_t * const *samples, uint32_t count);

/// @brief scsp_sound_feed_write() for a feed of 8-bit samples (scsp_sound_feed_pcm8_alloc(), #1265): the CPU copies
/// them, whatever scsp_sound_feed_dma_set() says.
/// @details samples need no alignment. //? What a sample costs on the console isn't measured: by longwords, a quarter
/// of the writes of a 16-bit feed's.
/// @param feed An open feed of 8-bit samples.
/// @param samples Array of per-channel sample pointers.
/// @param count Number of samples to write per channel.
/// @return How many samples were written, less than count when there is no room.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_feed_t music; // of scsp_sound_feed_pcm8_alloc(), opened
/// static int8_t left[256], right[256];
/// const int8_t *chans[2] = { left, right };
/// uint32_t taken = scsp_sound_feed_pcm8_write(&music, chans, 256);
/// @endcode
uint32_t scsp_sound_feed_pcm8_write(scsp_sound_feed_t *feed, const int8_t * const *samples, uint32_t count);

/* The samples by the SCU's DMA (#1070): with it on, scsp_sound_feed_write() starts a transfer from the program's memory
 * and returns, and the SH-2 goes on. Off, as a feed begins, the CPU copies them. It stays as it is set from play to play.
 *
 * What the program does for it:
 * - it leaves the samples as they are until scsp_sound_feed_dma_busy_get() says false. A program that writes once a frame
 *   from one buffer asks scsp_sound_feed_dma_wait() before it fills it again;
 * - it writes the feed before it sends the field's VDP1 list (vdp1_sync_cmdt_put()): both use SCU DMA level 0, and the
 *   list waits for the samples, while samples that find the list there are copied by the CPU. Its own transfers on level 0
 *   wait too. Levels 1 and 2, which the V-blank-in uses, aren't touched.
 *
 * A write goes by the CPU as before, whole or in part, where the DMA can't do it or would be waited for: level 0 in use, a
 * transfer of a feed still running, a call with interrupts masked (an interrupt handler's) or from the slave, samples out
 * of work RAM-H (work RAM-L, a cartridge), samples on an odd word when their place in the ring is on an even one or the
 * other way round, and fewer than 64. dma_samples counts what the DMA wrote. A sound written in pieces of an even number of
 * samples from a 4-aligned buffer always fits; after an odd piece, 4-aligned ones don't.
 *
 * Measured on the native with a field's uploads, 8 KB to each VDP (sdk/tests/feed_dma.py), 736 samples a field: the master
 * gives it 14,900 cycles of the field's 449,000 in mono and 28,800 in stereo with the CPU, 2,600 and 3,700 with the DMA. In
 * stereo after the VDP1's list, 25,100: nearly all by the CPU.
 *? On the console neither the time of the transfer (the native gives level 0 one cycle a write, and a level 2 one took
 *? 13.47, #520) nor what the SH-2 waits for the bus meanwhile is measured, so it is off unless a program asks for it. */
/// @brief Sets whether the SCU's DMA, on level 0, writes a feed's samples instead of the CPU.
/// @param feed An allocated feed.
/// @param dma Whether to use the DMA where it can.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 2, 8);
/// scsp_sound_feed_dma_set(&feed, true);
/// @endcode
void scsp_sound_feed_dma_set(scsp_sound_feed_t *feed, bool dma);

/// @brief Whether a feed's transfer is still running: until it ends, the samples given have to stay as they are.
/// @details One is running at a time, of all the feeds. It also says true while another transfer has level 0 after it.
/// @return true while the samples of the last scsp_sound_feed_write() may still be read.
///
/// ### Example
/// @code{.c}
/// bool mine = !scsp_sound_feed_dma_busy_get(); // the buffer given to the feed can be filled again
/// @endcode
bool scsp_sound_feed_dma_busy_get(void);

/// @brief Waits until no feed's transfer is running.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_feed_t feed; // from scsp_sound_feed_open, with its DMA on
/// extern void samples_make(int16_t *samples, uint32_t count); // the program's own
/// static int16_t left[736];
/// const int16_t * const chans[1] = { left };
/// scsp_sound_feed_dma_wait(); // the last frame's samples have gone
/// samples_make(left, 736);
/// scsp_sound_feed_write(&feed, chans, 736);
/// @endcode
void scsp_sound_feed_dma_wait(void);

/* Queues the key on of the feed's slots, all at the same sample, with the pitch and the level of play, and its pan
 * when the sound is mono; its loop fields aren't read. SCSP_SOUND_ERROR_NOT_READY while the ring isn't clear, or the DMA
 * is still writing (scsp_sound_feed_dma_set()): call it again later. With less than two blocks written, what is written
 * after this begins two blocks past the start. */
/// @brief Queues the key on of the feed's slots with the pitch and level of play.
/// @param feed An open feed with enough written.
/// @param play Pitch, level and pan for the play.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_NOT_READY,
/// or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 1, 8);
/// scsp_sound_feed_open(&feed, 0, 1);
/// scsp_sound_play_t play = { .oct = 0, .fns = 0, .level = 0, .pan = 0 };
/// int32_t err = scsp_sound_feed_start(&feed, &play);
/// @endcode
int32_t scsp_sound_feed_start(scsp_sound_feed_t *feed, const scsp_sound_play_t *play);

/* At least how many samples of a channel are written and not yet played. */
/// @brief At least how many samples of a channel are written and not yet played.
/// @param feed A feed.
/// @return Minimum samples ahead of the slot.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_feed_t feed; // from scsp_sound_feed_open
/// uint32_t ahead = scsp_sound_feed_ahead_get(&feed);
/// @endcode
uint32_t scsp_sound_feed_ahead_get(const scsp_sound_feed_t *feed);

/* The driver's count of the blocks the slot has entered: a position in the sound, to the block. */
/// @brief The blocks the slot has entered since the feed started, of 4,096 samples or a short feed's, modulo 65,536.
///
/// @details The slot plays in the block of this number, counted from the sound's first, the silence of an underrun
/// counted too. With the CPU's timer it places the slot within the block (codec/video_play.h). The driver updates it in
/// its loop, about once a millisecond.
/// @param feed A feed.
/// @return The count; 0 before the slot leaves the first block, and for a feed that isn't open.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_feed_t feed; // from scsp_sound_feed_open
/// uint32_t at_least = (uint32_t)scsp_sound_feed_entered_get(&feed) * SCSP_SOUND_RING_BLOCK;
/// @endcode
uint16_t scsp_sound_feed_entered_get(const scsp_sound_feed_t *feed);

/* Whether the slots have played all that was written: the end of a sound to which nothing more is written. */
/// @brief Whether the slots have played all that was written.
/// @param feed A feed.
/// @return true when every written block has been played, false otherwise.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_feed_t feed; // from scsp_sound_feed_open
/// bool done = scsp_sound_feed_played_get(&feed);
/// @endcode
bool scsp_sound_feed_played_get(const scsp_sound_feed_t *feed);

/* Queues the stop of the feed's slots. After SCSP_SOUND_ERROR_QUEUE_FULL the feed isn't stopped: call it again. */
/// @brief Queues the stop of the feed's slots.
/// @param feed An open feed.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// scsp_sound_feed_t feed;
/// scsp_sound_feed_alloc(&feed, 1, 8);
/// scsp_sound_feed_open(&feed, 0, 1);
/// int32_t err = scsp_sound_feed_stop(&feed);
/// @endcode
int32_t scsp_sound_feed_stop(scsp_sound_feed_t *feed);

/* A sound in the program's memory played as it is (#935, Sebastian Toyos, 24-12-2026): any length, 8 or 16 bits, one
 * channel or two, through a feed that an update a frame keeps ahead of the slot. The memory is read while it plays.
 *
 * Cost. Sound RAM: 65,560 bytes for each scsp_sound_pcm_t, taken at its first play and kept until scsp_sound_init(). It
 * starts some updates after the call. Three blocks of 4,096 samples, or the whole of a shorter sound, are written first, a
 * block an update; and the driver clears the feed's ring before that, 7 frames of one channel and 13 of two on the native,
 * but it does it at the end of a sound for the next one: only the first, or one with other channels or slot, waits. Its end is known a block at a time: up to 4,096
 * samples after the last one, 93 ms at 44,100 Hz. */
/// @brief The samples of a sound in the program's memory, signed and big-endian.
typedef struct scsp_sound_pcm_data {
	/// @brief The first sample of each channel: the left and the right, or one.
	const void *samples[SCSP_SOUND_FEED_CHANNELS_MAX];
	/// @brief The samples of a channel.
	uint32_t count;
	/// @brief true for samples of 8 bits.
	bool pcm8b;
} scsp_sound_pcm_data_t;

/// @brief A sound played from memory: zeroed before its first play, as a static one is.
typedef struct scsp_sound_pcm {
	/// @brief Its feed.
	scsp_sound_feed_t feed;
	/// @brief What it plays.
	scsp_sound_pcm_data_t data;
	/// @brief Its pitch, level and pan.
	scsp_sound_play_t play;
	/// @brief The samples of a channel already in the feed.
	uint32_t at;
	/// @brief The scsp_sound_init() its sound RAM is from.
	uint32_t starts;
	/// @brief What its slots were given to when its feed was opened.
	uint16_t takes[SCSP_SOUND_FEED_CHANNELS_MAX];
	/// @brief The channels its feed is open for, waiting for another sound; 0 for none.
	uint8_t ready;
	/// @brief Whether it plays, for scsp_pcm.c.
	volatile uint8_t state;
} scsp_sound_pcm_t;

/// @brief Plays samples of the program's memory. The updates after it start them.
/// @chip SCSP, through the driver's mailbox
/// @param pcm The sound; one that plays stops first.
/// @param slot The slot, 0 to 31; two channels take the next one too. Another sound played on them ends this one.
/// @param channels 1 or 2.
/// @param data What to play. The samples stay where they are until it ends.
/// @param play The pitch, the level and the pan; two channels play left and right, whatever the pan. Its loop isn't used.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_NO_ROOM, SCSP_SOUND_ERROR_QUEUE_FULL or
/// SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// extern const int16_t shot[8192]; // the program's own
/// static scsp_sound_pcm_t pcm;
///
/// const scsp_sound_pcm_data_t data = { .samples = { shot }, .count = 8192 };
/// const scsp_sound_play_t play = { .oct = -1 }; // 22050 Hz
///
/// scsp_sound_pcm_play(&pcm, 0, 1, &data, &play);
/// @endcode
int32_t scsp_sound_pcm_play(scsp_sound_pcm_t *pcm, uint8_t slot, uint8_t channels, const scsp_sound_pcm_data_t *data,
    const scsp_sound_play_t *play);

/// @brief Copies the sound's next samples to sound RAM, and starts and ends it. Once a frame.
/// @param pcm The sound.
/// @details It may be called from the vertical blank's handler, over any call of the program's to these functions. It
/// copies up to 4,096 samples of a channel before the start, and 1,536 after it.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_pcm_t pcm; // from scsp_sound_pcm_play
/// scsp_sound_pcm_update(&pcm);
/// @endcode
void scsp_sound_pcm_update(scsp_sound_pcm_t *pcm);

/// @brief Whether the sound plays, from its play to its end.
/// @param pcm The sound.
/// @return false before a play, after its end or a stop, and after scsp_sound_init().
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_pcm_t pcm;
/// bool playing = scsp_sound_pcm_playing(&pcm);
/// @endcode
bool scsp_sound_pcm_playing(const scsp_sound_pcm_t *pcm);

/// @brief Stops the sound.
/// @param pcm The sound.
/// @return SCSP_SOUND_OK, also when nothing plays, or SCSP_SOUND_ERROR_QUEUE_FULL, and it goes on.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_pcm_t pcm;
/// scsp_sound_pcm_stop(&pcm);
/// @endcode
int32_t scsp_sound_pcm_stop(scsp_sound_pcm_t *pcm);

/// @brief Changes the pitch, the level and the pan of the sound while it plays.
/// @param pcm The sound.
/// @param play What it plays with from now on, as in scsp_sound_pcm_play().
/// @return SCSP_SOUND_OK, also when nothing plays, SCSP_SOUND_ERROR_ARGUMENT or SCSP_SOUND_ERROR_QUEUE_FULL.
///
/// ### Example
/// @code{.c}
/// extern scsp_sound_pcm_t pcm;
/// const scsp_sound_play_t play = { .oct = 0, .level = 16 }; // 44100 Hz, 6 dB down
/// scsp_sound_pcm_change(&pcm, &play);
/// @endcode
int32_t scsp_sound_pcm_change(scsp_sound_pcm_t *pcm, const scsp_sound_play_t *play);

/* The commands the driver has executed since scsp_sound_init(), modulo 65536 (the mailbox's DONE). */
/// @brief The commands the driver has executed since scsp_sound_init(), modulo 65536.
/// @return The mailbox's DONE counter.
///
/// ### Example
/// @code{.c}
/// uint16_t done = scsp_sound_done_get();
/// @endcode
uint16_t scsp_sound_done_get(void);

/* Waits until the driver has taken every queued command off the queue. */
/// @brief Waits until the driver has taken every queued command off the queue.
///
/// ### Example
/// @code{.c}
/// scsp_sound_sync();
/// @endcode
void scsp_sound_sync(void);

__END_DECLS

#endif /* !_JANUS_SCSP_H_ */
