/**
 *    Name:         cd_level.h
 *    Description:  The level of the CD's sound, whole and by bands, measured by the SCSP's DSP (#1005)
 *    Version:      0.2.1
 *    Created:      24-12-2026
 *    Modified:     25-12-2026 (0.2.1: beside scsp/dsp.h, #1019); 24-12-2026 (0.2.0: a band of one side's sound, #935)
 *    Author:       Sebastian Toyos
 *
 *    The CD block sends a playing audio track straight to the SCSP, and only the SCSP's DSP can read it: its external
 *    input, EXTS (SCSP User's Manual ST-077-R2, p. 107), "cannot be accessed" by either CPU. So a DSP program measures it
 *    at every sample and leaves each level in EFREG, which the CPUs do read (p. 107).
 *
 *    What it costs:
 *      - The DSP: SCSP_CD_LEVEL_STEPS(bands) of its 128 steps, 15 for the whole level and 11 a band,
 *        and one more for each side a band takes alone. It runs one program,
 *        so while this one runs there is no other: no effect on the slots' sound. The one started last has it: this
 *        takes an effect of the program's out (scsp/dsp.h), and loading one takes this out, whose outputs aren't levels.
 *      - Sound RAM: none, and no access to it once started. The 68000: nothing, driver or not.
 *      - The SH-2: scsp_cd_level_start() once, and a read of a word a level in scsp_cd_level_get().
 *      - EFREG 0 to 1 + bands. The DAC plays an EFREG at the EFSDL of the slot of its number (p. 86-87), which is 0
 *        with Janus's driver: a program that sets it (scsp_sound_dsp_return_set(), or scsp/slot.h) puts those back at 0.
 *    A program that doesn't call it links none of it.
 */

#ifndef _JANUS_SCSP_CD_LEVEL_H_
#define _JANUS_SCSP_CD_LEVEL_H_

/// @file
/// @brief The level of the CD's sound, whole and by bands, measured by the SCSP's DSP.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @brief The most bands the DSP's 128 steps have room for: 10.
#define SCSP_CD_LEVEL_BANDS_MAX		10
/// @brief The DSP steps the program takes, of 128, for so many bands; one more for each side that some band takes alone.
#define SCSP_CD_LEVEL_STEPS(bands)	(15 + (11 * (bands)))
/// @brief The lowest centre a band can have, in Hz: below it the DSP's 13-bit coefficients (ST-077-R2 p. 107) miss it by
/// more than 2 %.
#define SCSP_CD_LEVEL_CENTRE_MIN	40
/// @brief The highest centre a band can have, in Hz: a sixth of the 44,100 samples a second, less a little, where the
/// filter's coefficient reaches 1, a coefficient's most.
#define SCSP_CD_LEVEL_CENTRE_MAX	7300
/// @brief The narrowest band: its width is its centre over this, or more.
#define SCSP_CD_LEVEL_NARROWEST		16
/// @brief The slowest level, in milliseconds.
#define SCSP_CD_LEVEL_TIME_MAX		93

/// @brief The sound a band is of: both channels' mean, the left's or the right's.
typedef enum scsp_cd_level_side {
	/// @brief Both channels' mean: what a band that doesn't say has.
	SCSP_CD_LEVEL_BOTH,
	/// @brief The left channel.
	SCSP_CD_LEVEL_LEFT,
	/// @brief The right channel.
	SCSP_CD_LEVEL_RIGHT
} scsp_cd_level_side_t;

/// @brief A band of the CD's sound: two poles, a tone at its centre whole and one at either side of its width at 0.71
/// (-3 dB). In the highest ones what is over the centre comes a little louder: a 7300 Hz tone, 1.12 in a band at 5600.
typedef struct scsp_cd_level_band {
	/// @brief Its centre in Hz, SCSP_CD_LEVEL_CENTRE_MIN to SCSP_CD_LEVEL_CENTRE_MAX.
	uint16_t centre;
	/// @brief Its width in Hz, from centre / SCSP_CD_LEVEL_NARROWEST to less than centre.
	uint16_t width;
	/// @brief Which sound it is of: SCSP_CD_LEVEL_BOTH, 0, when it isn't given.
	scsp_cd_level_side_t side;
} scsp_cd_level_band_t;

/// @brief The levels: each the mean of the samples' absolute values, 0 to 32767, in the track's own 16-bit units.
typedef struct scsp_cd_level {
	/// @brief The left channel, whole.
	uint16_t left;
	/// @brief The right channel, whole.
	uint16_t right;
	/// @brief Each band, in scsp_cd_level_start()'s order; 0 past its count.
	uint16_t bands[SCSP_CD_LEVEL_BANDS_MAX];
} scsp_cd_level_t;

/* The level is the mean absolute value and not the square's: the DSP keeps 24 bits, and a square would spend them on
 * half the decibels. A sine of amplitude A gives 2 A / pi, 0.637 A. It is measured before EFSDL and MVOL: the track's own
 * level, whatever is heard of it.
 *
 * time is the mean's: it is exponential, and a level that changes has come 63 % of the way after it, 95 % after three.
 * The DSP counts it as 4096 / n samples, so it is 93 ms over 1, 2, 3...: 93, 46, 31, 23. A short one follows the beat; a
 * long one keeps a low note's level from shaking with its wave (at 23 ms, a 60 Hz sine's by some 4 %). Every product of
 * the DSP drops what is under a unit, so a level comes out short by up to time / 3 of its 32767 units: 31 at the
 * slowest, 8 at 23 ms.
 *
 * Call it after scsp_init() or scsp_sound_init(), which stop the DSP; scsp_dsp_stop() takes it out, and the levels stay as
 * they were. It may be called again with other bands: the levels start over. It uses the DSP's RBL and RBP
 * (scsp_rbl_rbp_set()), and for less than a millisecond the sound RAM word at 0x3FE, which it puts back: the 68000's
 * vector 255, that no interrupt of the SCSP's uses. */
/// @brief Starts measuring the CD's sound with the SCSP's DSP: each channel's whole level, and count bands'.
/// @chip SCSP (DSP program, COEF, MADRS, RBL and RBP)
/// @param bands The bands, or NULL with a count of 0 for the whole level alone.
/// @param count How many bands, 0 to SCSP_CD_LEVEL_BANDS_MAX.
/// @param time The time the levels are the mean of, in milliseconds, 1 to SCSP_CD_LEVEL_TIME_MAX.
/// @return SCSP_SOUND_OK, SCSP_SOUND_ERROR_ARGUMENT, or SCSP_SOUND_ERROR_NOT_READY when the DSP didn't answer: then it is
/// left stopped.
///
/// ### Example
/// @code{.c}
/// // Four bands two octaves apart, each an octave wide, for four bars that follow the music
/// static const scsp_cd_level_band_t bands[4] = {
/// 	{ .centre = 90, .width = 64 }, { .centre = 360, .width = 255 },
/// 	{ .centre = 1440, .width = 1018 }, { .centre = 5760, .width = 4073 }
/// };
/// int32_t err = scsp_cd_level_start(bands, 4, 23);
/// if (err != SCSP_SOUND_OK) {
/// 	return;
/// }
/// @endcode
int32_t scsp_cd_level_start(const scsp_cd_level_band_t *bands, uint32_t count, uint16_t time);

/// @brief Reads the levels as they are now. Any time after scsp_cd_level_start(), as often as the program wants.
/// @chip SCSP (EFREG)
/// @param level Filled with the levels.
///
/// ### Example
/// @code{.c}
/// scsp_cd_level_t level;
/// scsp_cd_level_get(&level);
/// uint32_t bar = level.bands[0] / 512; // 0 to 63 dots
/// @endcode
void scsp_cd_level_get(scsp_cd_level_t *level);

__END_DECLS

#endif /* !_JANUS_SCSP_CD_LEVEL_H_ */
