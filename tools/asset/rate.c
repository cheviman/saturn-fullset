/**
 *    Name:         rate.c
 *    Description:  A sample taken to the lowest rate that keeps it (#974): see rate.h. Sound RAM is 512 KB and a sample is
 *                  often recorded at a rate its content doesn't use.
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.2.0: a loop past the ceiling moved to the nearest rate it is whole at, #986); 22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The measure. What a rate loses is what doesn't come back: the sample is taken down to it and up again by the
 *    resampler (audio.c), and the energy of the difference is set beside the energy of the whole sample, its mean left
 *    out. It is OutRunners's Saturn port's measure (outrunners-saturn, ports/headless/saturn_sound.c, the same
 *    author), with the tool's resampler in place of the port's shorter low-pass.
 *    //? It is what the rate can't hold and nothing else: a slot goes from a sample to the next in a line (ST-077-R2
 *    p. 11, "primary interpolation"), which dulls what is near the lower rate's half and isn't counted here.
 *
 *    The loop. Its length is its pitch, so it is kept to the sample: as many turns of it as make a whole number of samples
 *    at the new rate (at a half, two turns of an odd loop), and when that leaves the sample no smaller, the sample stays at
 *    its rate. One past its ceiling can't stay: it goes to the nearest rate under it at which one turn is whole, a part
 *    in the loop's length away at most, and its slot is given that rate, so the pitch is the one it had (#986). The
 *    resampler is given the loop as it plays, round and round, so its end meets its start.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "rate.h"

// How far apart the loop's start and what follows its end may be, for the loop to go round there: a step of a 16-bit
// sample.
#define SEAM_MOST		(1.0 / 32768.0)
// The loss given when nothing is lost: 10 log10 of the smallest part of the whole that is told from none.
#define LOSS_FLOOR		1e-12
// A decibel is a tenth of a power's logarithm, a twentieth of an amplitude's.
#define DB_POWER		10.0
#define DB_AMPLITUDE		20.0

void
rate_options_init(RateOptions *options)
{
	memset(options, 0, sizeof(*options));
	options->loss = RATE_LOSS_DEFAULT;
	options->silence = RATE_SILENCE_DEFAULT;
}

// A level in dB, under 0. Returns 0, or 1 with the reason on stderr.
static int
decibels_read(const char *option, const char *text, double *value)
{
	char *end;

	*value = strtod(text, &end);
	if (end == text || *end != '\0' || !isfinite(*value) || *value >= 0.0) {
		fprintf(stderr, "satasset: %s %s: a level in dB, under 0 (-34)\n", option, text);
		return 1;
	}
	return 0;
}

int
rate_option_take(int argc, char **argv, int *at, RateOptions *options)
{
	const char *option = argv[*at];
	const int rate = (strcmp(option, "--rate") == 0);
	const int loss = (strcmp(option, "--loss") == 0);

	if (!rate && !loss && strcmp(option, "--silence") != 0) {
		return 0;
	}
	if (*at + 1 >= argc) {
		fprintf(stderr, "satasset: %s needs a value\n", option);
		return -1;
	}
	const char *text = argv[++*at];
	if (rate) {
		options->lowers = 1;
		options->cuts = 1;
		options->automatic = (strcmp(text, "auto") == 0);
		if (options->automatic) {
			return 1;
		}
		char *end;
		const long hz = strtol(text, &end, 10);
		if (end == text || *end != '\0' || hz < AUDIO_RATE_MIN || hz > AUDIO_SCSP_RATE) {
			fprintf(stderr, "satasset: --rate %s: auto, or %d to %d Hz, what a slot plays at a sample's own rate "
				"(ST-077-R2 p. 73)\n", text, AUDIO_RATE_MIN, AUDIO_SCSP_RATE);
			return -1;
		}
		options->most = (uint32_t)hz;
		return 1;
	}
	if (loss) {
		options->has_loss = 1;
		return (decibels_read(option, text, &options->loss) == 0) ? 1 : -1;
	}
	options->cuts = 1;
	return (decibels_read(option, text, &options->silence) == 0) ? 1 : -1;
}

int
rate_options_check(const RateOptions *options)
{
	if (options->has_loss && !options->automatic) {
		fprintf(stderr, "satasset: --loss is what --rate auto may lose: it goes with it\n");
		return 1;
	}
	return 0;
}

static uint64_t
gcd64(uint64_t a, uint64_t b)
{
	while (b != 0) {
		const uint64_t t = a % b;
		a = b;
		b = t;
	}
	return a;
}

// The samples left without the silent end: those up to the last one that isn't under silence dB, and one at least.
static uint32_t
sounding_count(const float *samples, uint32_t count, double silence)
{
	const double least = pow(10.0, silence / DB_AMPLITUDE);

	while (count > 1 && fabs(samples[count - 1]) < least) {
		count--;
	}
	return count;
}

// The sample as it plays, `at` samples from its first: round its loop past its end and, when the loop is the whole
// sample, before its first too. Silence outside one that plays once.
static float
played_at(const RateSample *s, int64_t at)
{
	if (at < (int64_t)s->count && at >= 0) {
		return s->samples[at];
	}
	if (s->loop == RATE_NO_LOOP || (at < 0 && s->loop != 0)) {
		return 0.0f;
	}
	const int64_t length = (int64_t)s->count - s->loop;
	int64_t in_loop = (at - s->loop) % length;
	if (in_loop < 0) {
		in_loop += length;
	}
	return s->samples[s->loop + in_loop];
}

// What the sample loses when it comes back from lowered, in dB beside all of it. lowered starts `before` of the sample's
// samples ahead of its first; up and down are its rate's, as rate_lower's. Returns 0, or 1 when out of memory.
static int
loss_measure(const RateSample *s, const Audio *lowered, uint64_t before, uint32_t up, uint32_t down, double *loss)
{
	Audio back = { up, 1, lowered->frames, NULL };

	back.samples = malloc(((size_t)back.frames + 1) * sizeof(float));
	if (!back.samples) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	memcpy(back.samples, lowered->samples, (size_t)back.frames * sizeof(float));
	if (audio_resample(&back, down) != 0) {
		audio_free(&back);
		return 1;
	}
	double mean = 0.0;
	double whole = 0.0;
	double lost = 0.0;
	for (uint32_t i = 0; i < s->count; i++) {
		mean += s->samples[i];
	}
	mean /= s->count;
	for (uint32_t i = 0; i < s->count; i++) {
		const double value = s->samples[i];
		const double gone = value - back.samples[before + i];
		whole += (value - mean) * (value - mean);
		lost += gone * gone;
	}
	audio_free(&back);
	// A sample that never moves has no sound to lose.
	*loss = DB_POWER * log10(((whole > 0.0) ? lost / whole : 0.0) + LOSS_FLOOR);
	return 0;
}

// The sample at up / down of its rate, in result, and what it loses. Returns 0, 1 when its loop, kept whole, leaves it no
// smaller and it needn't go there (must), or -1 when out of memory, said on stderr.
static int
lower_to(const RateSample *s, uint32_t up, uint32_t down, int must, RateResult *result, double *loss)
{
	const int loops = (s->loop != RATE_NO_LOOP);
	const uint64_t reach = AUDIO_RESAMPLE_REACH;
	uint64_t turn = 0;		// the loop's samples at the new rate
	uint64_t start = 0;		// where it starts there
	uint64_t ahead = 0;		// samples at the new rate before the sample's first, and
	uint64_t before = 0;		// the same in the sample's
	uint64_t frames = s->count;	// what the resampler is given

	if (loops) {
		// The fewest turns whose samples at the new rate are whole, up / down being in its lowest terms.
		const uint64_t loop = s->count - s->loop;
		const uint64_t turns = down / gcd64(loop, down);
		turn = turns * loop / down * up;
		start = ((uint64_t)s->loop * up + down - 1) / down;
		// Before anything is resampled: with rates that have little in common the turns are hundreds.
		if (start + turn >= s->count && !must) {
			return 1;
		}
		// A loop that is the whole sample is resampled as if it had always been going round: it still starts at the
		// first sample, where a program may take every loop to start (libgame2d's playSoundEx).
		if (s->loop == 0) {
			ahead = (reach + turn - 1) / turn * turn;
			before = ahead / turn * turns * loop;
		}
		// Past the furthest the loop's end can be put, and past what comes back needs, as far as the resampler looks.
		frames = ((ahead + start + turn + 2 * (reach + 1)) * down + up - 1) / up;
	}

	// The resampler only takes the two rates' ratio: up and down stand for them, as half a rate may not be whole.
	Audio audio = { down, 1, (unsigned long)frames, NULL };
	audio.samples = malloc(((size_t)frames + 1) * sizeof(float));
	if (!audio.samples) {
		fprintf(stderr, "satasset: out of memory\n");
		return -1;
	}
	for (uint64_t i = 0; i < frames; i++) {
		audio.samples[i] = played_at(s, (int64_t)i - (int64_t)before);
	}
	if (audio_resample(&audio, up) != 0 || loss_measure(s, &audio, before, up, down, loss) != 0) {
		audio_free(&audio);
		return -1;
	}

	uint64_t count = audio.frames;
	if (loops) {
		float *y = audio.samples + ahead;
		// The first samples of the loop are made from what comes before it too, and the same ones a turn later from the
		// loop's end. The loop can start at any sample of it, so it starts at the first from which the two are the
		// same; reach samples in, they are.
		if (s->loop != 0) {
			const uint64_t first = start;
			start += reach;
			while (start > first && fabs((double)y[start - 1] - y[start - 1 + turn]) <= SEAM_MOST) {
				start--;
			}
			if (start + turn >= s->count && !must) {
				audio_free(&audio);
				return 1;
			}
		}
		y[start + turn] = y[start];
		count = start + turn + 1;
		memmove(audio.samples, y, (size_t)count * sizeof(float));
	}
	result->samples = audio.samples;
	result->count = (uint32_t)count;
	result->loop = loops ? (uint32_t)start : RATE_NO_LOOP;
	result->up = up;
	result->down = down;
	result->loss = *loss;
	return 0;
}

int
rate_lower(const char *path, const RateOptions *options, const RateSample *sample, RateResult *result)
{
	RateSample s = *sample;
	uint32_t tries[RATE_TRIES_MAX][2];
	unsigned try_count = 0;
	const int past = (s.rate > s.ceiling);	// it can't stay at its rate

	memset(result, 0, sizeof(*result));
	if (s.rate > AUDIO_RATE_MAX) {
		fprintf(stderr, "satasset: %s: %lu Hz is above the %d Hz this tool resamples (tools/asset/audio.h)\n", path,
			(unsigned long)s.rate, AUDIO_RATE_MAX);
		return 1;
	}
	if (options->cuts && s.loop == RATE_NO_LOOP) {
		s.count = sounding_count(s.samples, s.count, options->silence);
		result->silent = sample->count - s.count;
	}

	// The rates under its own, the lowest first.
	if (options->automatic) {
		for (uint32_t down = 4; down > 1; down /= 2) {
			if ((double)s.rate / down < s.ceiling) {
				tries[try_count][0] = 1;
				tries[try_count++][1] = down;
			}
		}
	}
	const uint32_t most = (options->lowers && !options->automatic && options->most < s.ceiling) ? options->most : s.ceiling;
	unsigned must_from = try_count;	// the tries from here on are taken with what they lose, and
	unsigned must = RATE_TRIES_MAX;	// this one whatever its size
	if (s.rate > most) {
		const uint32_t divisor = (uint32_t)gcd64(s.rate, most);
		tries[try_count][0] = most / divisor;
		tries[try_count++][1] = s.rate / divisor;
	}
	// The nearest rate no higher at which one turn of the loop is whole, for a sample that can't stay at its own.
	if (past && s.loop != RATE_NO_LOOP) {
		const uint32_t loop = s.count - s.loop;
		const uint32_t whole = (uint32_t)((uint64_t)loop * most / s.rate);
		if (whole != 0) {
			const uint32_t divisor = (uint32_t)gcd64(loop, whole);
			must = try_count;
			tries[try_count][0] = whole / divisor;
			tries[try_count++][1] = loop / divisor;
		}
	}

	for (unsigned i = 0; i < try_count; i++) {
		const uint32_t up = tries[i][0];
		const uint32_t down = tries[i][1];
		RateTry *refused = &result->refused[result->refused_count];
		double loss = 0.0;

		refused->up = up;
		refused->down = down;
		if ((double)up / down < s.slowest) {
			refused->why = RATE_SLOW;
			result->refused_count++;
			continue;
		}
		const int failed = lower_to(&s, up, down, i == must, result, &loss);
		if (failed < 0) {
			return 1;
		}
		if (failed) {
			refused->why = RATE_LOOP;
			result->refused_count++;
			continue;
		}
		// A half and a quarter are for what they lose; the rate asked for, or the ceiling, is taken with what it loses.
		if (options->automatic && up == 1 && loss >= options->loss && !(past && i >= must_from)) {
			refused->why = RATE_LOSES;
			refused->loss = loss;
			result->refused_count++;
			free(result->samples);
			result->samples = NULL;
			continue;
		}
		return 0;
	}
	if (past) {
		fprintf(stderr, "satasset: %s: its loop of %lu samples has no whole one at %lu Hz or less, and it is at %lu Hz\n", path,
			(unsigned long)(s.count - s.loop), (unsigned long)most, (unsigned long)s.rate);
		return 1;
	}

	// At its own rate.
	const int loops = (s.loop != RATE_NO_LOOP);
	result->samples = malloc(((size_t)s.count + 1) * sizeof(float));
	if (!result->samples) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	memcpy(result->samples, s.samples, (size_t)s.count * sizeof(float));
	if (loops) {
		result->samples[s.count] = s.samples[s.loop];
	}
	result->count = s.count + (loops ? 1 : 0);
	result->loop = s.loop;
	result->up = 1;
	result->down = 1;
	return 0;
}

// What snprintf adds at the end of text, which has RATE_TEXT_MAX characters.
#define TEXT_ADD(text, ...)	snprintf((text) + strlen(text), RATE_TEXT_MAX - strlen(text), __VA_ARGS__)

void
rate_describe(const RateOptions *options, const RateSample *sample, const RateResult *result, char *text)
{
	// Half a rate, or a quarter, may not be whole: %.8g has 11025's quarter, 2756.25.
	const double rate = (double)sample->rate * result->up / result->down;

	text[0] = '\0';
	if (result->up == result->down) {
		TEXT_ADD(text, "%.8g Hz%s", rate, options->lowers ? " kept" : "");
	} else {
		TEXT_ADD(text, "%.8g Hz (from %lu Hz), %.1f dB lost", rate, (unsigned long)sample->rate, result->loss);
	}
	for (unsigned i = 0; i < result->refused_count; i++) {
		const RateTry *refused = &result->refused[i];
		TEXT_ADD(text, "%s%.8g Hz: ", (i == 0) ? " (" : "; ", (double)sample->rate * refused->up / refused->down);
		if (refused->why == RATE_LOSES) {
			TEXT_ADD(text, "%.1f dB lost", refused->loss);
		} else if (refused->why == RATE_LOOP) {
			TEXT_ADD(text, "its loop of %lu samples isn't whole there in fewer", (unsigned long)(sample->count - sample->loop));
		} else {
			TEXT_ADD(text, "slower than a slot plays it");
		}
	}
	if (result->refused_count > 0) {
		TEXT_ADD(text, ")");
	}
	if (result->silent > 0) {
		TEXT_ADD(text, ", its silent end cut (under %.8g dB, %lu sample%s)", options->silence, (unsigned long)result->silent,
			(result->silent == 1) ? "" : "s");
	}
}
