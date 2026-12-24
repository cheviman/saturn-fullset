/**
 *    Name:         rate.h
 *    Description:  A sample taken to the lowest rate that keeps it (#974): what satasset's pcm and song formats do with
 *                  --rate, --loss and --silence (rate.c).
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.2.0: a loop past the ceiling moved to the nearest rate it is whole at, #986); 22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_RATE_H
#define SATASSET_RATE_H

#include <stddef.h>
#include <stdint.h>

// The options, for a format's usage line.
#define RATE_USAGE		"[--rate <hz>|auto] [--loss <dB>] [--silence <dB>]"
// What --rate auto lets a rate lose when --loss doesn't say, in dB beside the whole sample. OutRunners's Saturn port took
// 96 of its 235 sounds down by this measure, to a half under -24 dB and to a quarter under -34 (#974): this is the
// stricter of its two, so nothing goes down by default that the port would have kept.
#define RATE_LOSS_DEFAULT	(-34.0)
// The level a sample's end is silence under when --silence doesn't say, in dB under full scale: the one the qoa format
// takes a window for silence at (qoa.c), 32 steps of a 16-bit sample, and only 0 itself in 8 bits.
#define RATE_SILENCE_DEFAULT	(-60.0)
// A sample with no loop: it plays once.
#define RATE_NO_LOOP		UINT32_MAX
// The most rates one sample is tried at: a quarter, a half, 44,100 Hz for a source past it, and the nearest under it at
// which its loop is whole.
#define RATE_TRIES_MAX		4
// Room for what rate_describe writes.
#define RATE_TEXT_MAX		512

// The three options, as the command line gives them.
typedef struct {
	int lowers;			// --rate was given
	int automatic;			// --rate auto: the lowest of the sample's rate, a half and a quarter that loses
					// less than loss
	uint32_t most;			// --rate <hz>: the most a sample's rate may be
	int has_loss;			// --loss was given
	double loss;			// dB, under 0
	int cuts;			// a sample that plays once loses its silent end: with --rate or --silence
	double silence;			// dB under full scale, under 0
} RateOptions;

// A sample to lower. With a loop it ends at the loop's end: the loop is its samples from loop to count.
typedef struct {
	const float *samples;		// -1.0 to 1.0
	uint32_t count;
	uint32_t loop;			// the loop's first sample, or RATE_NO_LOOP
	uint32_t rate;			// Hz
	uint32_t ceiling;		// the most its rate may be, whatever the options say; UINT32_MAX for no bound
	double slowest;			// the least its new rate may be, as a part of its rate: a slot doesn't step slower
} RateSample;

// Why a rate wasn't the one taken.
typedef enum {
	RATE_LOSES,			// it loses more than is let: loss says how much
	RATE_LOOP,			// its loop, kept whole, leaves the sample no smaller
	RATE_SLOW			// a slot couldn't step it that slow
} RateRefusal;

typedef struct {
	uint32_t up, down;		// the rate tried is up / down of the sample's
	RateRefusal why;
	double loss;			// dB, with RATE_LOSES
} RateTry;

// What rate_lower made.
typedef struct {
	float *samples;			// malloc'd: the caller frees it. With a loop, its last sample is the loop's first
					// again, as a slot reads it at LEA (ST-077-R2 p. 38)
	uint32_t count;			// that one included
	uint32_t loop;			// where the loop starts now, or RATE_NO_LOOP
	uint32_t up, down;		// its rate is up / down of the sample's: 1 / 1 when it stays
	double loss;			// dB beside the whole sample, when the rate is another
	uint32_t silent;		// the samples of its silent end, cut
	RateTry refused[RATE_TRIES_MAX];
	unsigned refused_count;
} RateResult;

// The options when the command line gives none: nothing is lowered or cut.
void rate_options_init(RateOptions *options);

// Takes argv[*at] and its value when it is one of the three, leaving *at at the value. Returns 1 taken, 0 not one of
// them, -1 with the reason on stderr.
int rate_option_take(int argc, char **argv, int *at, RateOptions *options);

// Whether the options go together, once all are read. Returns 0, or 1 with the reason on stderr.
int rate_options_check(const RateOptions *options);

// Lowers sample as the options say, or leaves it at its rate: its silent end cut when it plays once, its loop a whole
// number of samples when it has one. A sample past its ceiling whose loop isn't whole at the rate it would take goes to the
// nearest one under it where one turn is (#986). Returns 0, or 1 with the reason on stderr, path the file it is from: out of
// memory, a rate past audio.h's AUDIO_RATE_MAX, or a sample past its ceiling whose loop has no whole sample under it.
int rate_lower(const char *path, const RateOptions *options, const RateSample *sample, RateResult *result);

// One line of what was done, for the author to judge: the rate out and in, what it lost, what a lower one would have, and
// the silence cut. text has RATE_TEXT_MAX characters.
void rate_describe(const RateOptions *options, const RateSample *sample, const RateResult *result, char *text);

#endif
