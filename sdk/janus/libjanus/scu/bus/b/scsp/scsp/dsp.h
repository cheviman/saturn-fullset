/**
 *    Name:         dsp.h
 *    Description:  A program of the program's own for the SCSP's DSP, an echo or any other effect: loading it, the sound RAM
 *                  its ring buffer takes, and how much of each slot goes in and of each output comes out (#1019)
 *    Version:      0.2.0
 *    Created:      25-12-2026
 *    Modified:     30-12-2026 (0.2.0: the ring's silent word, TEMP and MEMS cleared at a load, each step's
 *                  accesses written last, #1238)
 *    Author:       Sebastian Toyos
 *
 *    The path of a sound through the DSP (SCSP User's Manual ST-077-R2, 4.2): a slot sends to one of the 16 inputs the DSP
 *    calls MIXS, as loud as its IMXL says; the DSP runs its 128 steps at every sample and leaves its results in 16 outputs,
 *    EFREG; and output n reaches the DAC by slot n's EFSDL and EFPAN. So loading an effect isn't heard: a send and a return
 *    are set too, and without them the effect runs on silence.
 *
 *    One DSP, one program: the one loaded last has it. scsp_dsp_program_load() takes out what was running, the meter of the
 *    CD's level too (scsp/cd_level.h), and scsp_cd_level_start() takes out this one. After it scsp_cd_level_get()
 *    reads the new program's outputs, which aren't levels: a program that wants both by turns starts each again, and one
 *    that wants both at once has the meter's steps to write into its own program.
 */

#ifndef _JANUS_SCSP_DSP_H_
#define _JANUS_SCSP_DSP_H_

/// @file
/// @brief A DSP program of the program's own: its load, its ring buffer, and the slots' sends and the outputs' returns.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @brief The coefficients, COEF: 64 words (ST-077-R2 p. 31, 107).
#define SCSP_DSP_COEF_MAX		64
/// @brief The addresses, MADRS: 32 words (ST-077-R2 p. 31, 107).
#define SCSP_DSP_MADRS_MAX		32
/// @brief The program's steps, MPRO: 128 (ST-077-R2 p. 32, 107).
#define SCSP_DSP_STEPS_MAX		128
/// @brief The words of a step: 4, 64 bits.
#define SCSP_DSP_STEP_WORDS		4
/// @brief The slots' ways in, MIXS, and the ways out, EFREG: 16 of each (ST-077-R2 p. 107).
#define SCSP_DSP_CHANNELS		16
/// @brief The loudest send or return, IMXL and EFSDL: 0 dB; each one less is 6 dB down, and 0 is nothing.
#define SCSP_DSP_LEVEL_MAX		7
/// @brief For scsp_dsp_program_load(): the program doesn't use sound RAM.
#define SCSP_DSP_RING_NONE		0xFFFFFFFFUL
/// @brief The ring's silent word for a program that reads it as floats (steps without NOFL): there 0000H isn't silence but
/// half of full scale.
//? The float format, a sign, 4 bits of exponent and 11 of mantissa, is the native emulator's (integerADspFloat(0) is this
//? word and dspFloatAInteger(0000H) is 400000H of 24 bits): ST-077-R2 doesn't give it and the console hasn't been asked.
#define SCSP_DSP_RING_SILENCE_FLOAT	0x6000

/// @brief A program for the DSP. Each part is the words of its registers as they are, the first one's first; what isn't
/// given of a part is 0, and a step of zeros does nothing.
typedef struct scsp_dsp_program {
	/// @brief COEF's words, 700H on: 13 bits signed at the top of each. NULL with a count of 0.
	const uint16_t *coef;
	/// @brief MADRS's words, 780H on: addresses in words, from the ring buffer's start. NULL with a count of 0.
	const uint16_t *madrs;
	/// @brief MPRO's words, 800H on: SCSP_DSP_STEP_WORDS a step.
	const uint16_t *steps;
	/// @brief How many of COEF's, 0 to SCSP_DSP_COEF_MAX.
	uint8_t coef_count;
	/// @brief How many of MADRS's, 0 to SCSP_DSP_MADRS_MAX.
	uint8_t madrs_count;
	/// @brief How many steps, 1 to SCSP_DSP_STEPS_MAX.
	uint8_t step_count;
	/// @brief RBL, the ring buffer's length, 0 to SCSP_RBL_MAX: SCSP_RING_BUFFER_BYTES(rbl) bytes, 16 KB at 0. At 44,100
	/// samples a second and a word each, 8192 words are 186 ms of echo.
	uint8_t rbl;
	/// @brief The word the ring is cleared with: what the program reads as silence. 0, the value left out, for one that reads
	/// it as it is (NOFL); SCSP_DSP_RING_SILENCE_FLOAT for one that reads floats; scsp_dsp_program_ring_silence_get() says
	/// which from the steps. Not looked at with SCSP_DSP_RING_NONE.
	uint16_t ring_silence;
} scsp_dsp_program_t;

/// @brief The ring's silent word by a program's own steps.
/// @chip SCSP (DSP program)
/// @details For a program that comes from a file and doesn't say it. A program that reads the ring both ways has no word
/// silent for both: this is the floats'.
/// @param program Its steps and step_count are read, by words, so they may be in sound RAM.
/// @return SCSP_DSP_RING_SILENCE_FLOAT if a step reads the ring as a float, 0 if none does or the steps can't be read.
///
/// ### Example
/// @code{.c}
/// extern scsp_dsp_program_t effect;
/// effect.ring_silence = scsp_dsp_program_ring_silence_get(&effect);
/// @endcode
uint16_t scsp_dsp_program_ring_silence_get(const scsp_dsp_program_t *program);

/* The order is what keeps sound RAM safe: the DSP is stopped first, then RBL and RBP say where the ring is, the ring is
 * cleared (what was there would be heard as the first echoes), TEMP and MEMS too (what the program before left), COEF and
 * MADRS go in, and the steps last, each with its word of sound RAM's accesses after its other three.
 *
 * Checked: the counts, that the ring is on RBP's boundary and inside sound RAM, and, with SCSP_DSP_RING_NONE, that no step
 * writes sound RAM. Not checked: an address of a step that doesn't go round the ring (TABLE), which reaches 128 KB from the
 * ring's start wherever the ring ends, and whether the ring is over something else's memory: scsp_sound_dsp_ring_take()
 * gives a place that isn't.
 * //? The manual says what COEF, MADRS and MPRO are and not the bits of a step: the one that writes sound RAM is where the
 * native emulator reads it (scsp_cd_level.c), which runs the commercial games' programs. */
/// @brief Loads a program into the SCSP's DSP and starts it, in the place of the one that was there.
/// @chip SCSP (DSP program, COEF, MADRS, TEMP, MEMS, RBL and RBP) and the ring buffer's sound RAM
/// @details Call it after scsp_init() or scsp_sound_init(), which stop the DSP and forget its program. It needs no sound
/// driver. Its parts may be in sound RAM: they are read by words. scsp_dsp_stop() takes the program out; the returns stay as
/// they were.
/// The ring is filled with the program's ring_silence, and TEMP and MEMS with 0: a program that wants words of its own in
/// MEMS writes them after the load. EFREG is left as it was: an output the new program doesn't write holds what the one
/// before left there.
/// While the steps are being written the outputs aren't right (ST-077-R2 p. 81): a program that changes one effect for
/// another sets its returns to 0 before (scsp_sound_dsp_return_set(), then scsp_sound_sync()) and gives them back after,
/// and so does one that takes its effect out.
/// @param program The program.
/// @param ring The ring buffer's first byte in sound RAM, a multiple of 8 KB, as scsp_sound_dsp_ring_take() gives it; or
/// SCSP_DSP_RING_NONE.
/// @return SCSP_SOUND_OK or SCSP_SOUND_ERROR_ARGUMENT, and then the program that was there goes on.
///
/// ### Example
/// @code{.c}
/// // Slot 0's sound and its echo, 0.1 s later: the program's own words, from its tool or its file
/// extern const uint16_t echo_coef[2];
/// extern const uint16_t echo_madrs[2];
/// extern const uint16_t echo_steps[8 * SCSP_DSP_STEP_WORDS];
/// const scsp_dsp_program_t echo = {
/// 	.coef = echo_coef, .madrs = echo_madrs, .steps = echo_steps,
/// 	.coef_count = 2, .madrs_count = 2, .step_count = 8, .rbl = 0
/// };
/// uint32_t ring;
/// if (scsp_sound_dsp_ring_take(&ring, echo.rbl, 0) != SCSP_SOUND_OK ||
///     scsp_dsp_program_load(&echo, ring) != SCSP_SOUND_OK) {
/// 	return;
/// }
/// scsp_sound_dsp_send_set(0, 0, SCSP_DSP_LEVEL_MAX);
/// scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX - 1, 0);
/// @endcode
int32_t scsp_dsp_program_load(const scsp_dsp_program_t *program, uint32_t ring);

/* RBP is in steps of 8 KB (scsp/control.h), and the driver's memory is taken from the bottom up: what is skipped to reach
 * the boundary, up to 8 KB, is lost. Taken before the samples it is the driver's own rest. As a sample's, the room is given
 * back by the next scsp_sound_init() only: a program that changes its effect takes one ring as long as the longest. */
/// @brief Takes room for a DSP program's ring buffer in the sound RAM the driver leaves free.
/// @chip SCSP (sound RAM)
/// @param ring Filled with its first byte, for scsp_dsp_program_load(); left as it was on an error.
/// @param rbl The ring's length, as the program's: 0 to SCSP_RBL_MAX.
/// @param tables Bytes more after the ring, for a program that reads or writes there by addresses of its own; rounded up to
/// 4, and cleared. 0 for none.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_NO_ROOM or SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// uint32_t ring;
/// if (scsp_sound_dsp_ring_take(&ring, 0, 0) != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_sound_dsp_ring_take(uint32_t *ring, uint8_t rbl, uint32_t tables);

/* The driver's (SEND, scsp/sound.h), and not a write of the slot's word here: a slot's registers are the 68000's while it
 * runs. A program without the driver writes them itself, SCSP_SLOT_WORD_IMXL and SCSP_SLOT_WORD_PAN (scsp/slot.h). */
/// @brief Sets how much of a slot's sound goes into the DSP, and by which of its inputs.
/// @chip SCSP, through the driver's mailbox (ISEL and IMXL)
/// @details It is the slot's: whatever plays on it from then on, a sample, a feed or a song's voice, is sent too. The slots
/// start at 0, and go back to it at the next scsp_sound_init(). What a slot sends directly doesn't change.
/// @param slot The slot, 0 to 31.
/// @param input Which MIXS, ISEL: 0 to SCSP_DSP_CHANNELS - 1. Slots with the same one are added, and nothing holds the sum:
/// two at full level need a 6 here, four a 5 (ST-077-R2 p. 84-85).
/// @param level IMXL, 0 (nothing) to SCSP_DSP_LEVEL_MAX (0 dB), a step 6 dB.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_dsp_send_set(3, 0, SCSP_DSP_LEVEL_MAX);
/// @endcode
int32_t scsp_sound_dsp_send_set(uint8_t slot, uint8_t input, uint8_t level);

/// @brief Sets how loud one of the DSP's outputs reaches the DAC, and where.
/// @chip SCSP, through the driver's mailbox (EFSDL and EFPAN of the slot of the output's number)
/// @details The slot's own sound doesn't change. The outputs start at 0, and go back to it at the next scsp_sound_init().
/// With scsp_cd_level_start() after it they go back to 0 first: the levels it leaves in the outputs aren't a sound.
/// @param output Which EFREG: 0 to SCSP_DSP_CHANNELS - 1.
/// @param level EFSDL, 0 (nothing) to SCSP_DSP_LEVEL_MAX (0 dB), a step 6 dB.
/// @param pan EFPAN, as scsp_sound_play_t's pan field.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, SCSP_SOUND_ERROR_QUEUE_FULL or SCSP_SOUND_ERROR_NOT_LOADED.
///
/// ### Example
/// @code{.c}
/// int32_t r = scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX, 0);
/// @endcode
int32_t scsp_sound_dsp_return_set(uint8_t output, uint8_t level, uint8_t pan);

__END_DECLS

#endif /* !_JANUS_SCSP_DSP_H_ */
