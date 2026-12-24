/**
 *    Name:         module_song.c
 *    Description:  satasset's song format from a tracker's module (#707): the module (module.c) is played here, tick by
 *                  tick, from its first order until it comes back to a row as it was, and what each tick leaves in each
 *                  voice becomes the song's events: a key on with its sample, pitch, level and place, a pitch and a
 *                  level whenever they change, a key off. The driver plays them as it plays a .mid's (scsp/song.h): it
 *                  knows nothing of rows, ticks or effects.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A voice is a slot. A channel keeps its own from its first note on; an IT's new note action leaves the old note on
 *    its slot and gives the new one another. A module's channel is the song's track, so the game turns it off and on.
 *
 *    What the four formats do is written from their descriptions (module.c names them), and where those say nothing or
 *    differ it was measured on libopenmpt 0.7.3's render of modules of one effect each (sdk/tests/tracker,
 *    tools/tests/satasset_module.py, which keeps the check): those places say "measured". No player's code was read.
 *
 *    The levels: a module says nothing of what its sum does past full scale, and a tracker leaves it to its mixer. Here
 *    the most the voices can add up to on a side, each at its sample's peak, is worked out for every tick, and the whole
 *    song is lowered by one gain until that fits the DAC. A voice at full volume in the centre is at most TL 0.
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module_song.h"
#include <scsp/song.h>

// The SCSP's output rate (ST-077-R2 p. 10).
#define SCSP_RATE		44100.0
// A tick is 2.5 / tempo seconds.
#define TICK_SECONDS		2.5
// The middle note: a sample at its own rate.
#define NOTE_MIDDLE		60
// Periods. Linear ones are 64ths of a semitone and the Amiga's are quarters of its own unit, so a slide's parameter is 4
// of either. The middle note's, and the rate it is at.
#define SEMITONE		64.0
#define OCTAVE			(12.0 * SEMITONE)
#define PERIOD_MIDDLE		1712.0
#define RATE_MIDDLE		8363.0
// A PAL Amiga's clock over its period gives the rate: 7,093,789.2 Hz / 2.
#define AMIGA_CLOCK		3546894.6
#define PORTA_UNIT		4.0
// The period an Amiga-style slide stops at: a quarter of a unit of its own.
#define PERIOD_LEAST		1.0
#define VOLUME_MAX		64
#define GLOBAL_MAX		128
#define FADE_FULL		65536.0
#define PAN_CENTRE		128
#define PAN_BYTE_MAX		255.0
#define WAVE_POINTS		64
#define DELAY_NEVER		0xFFFF
// ProTracker's three octaves.
#define MOD_NOTE_FIRST		48
#define MOD_NOTE_LAST		83
// Where a MOD's slides stop, and its notes at the top: C-1, and a quarter of the first octave's B (measured).
#define MOD_PERIOD_LEAST	113.25
#define MOD_PERIOD_MOST		856.0
// The effects a build names before it stops: past these the module needs more than a look at each row.
#define REFUSED_SHOWN		20
// A song longer than this isn't one that ends: a pattern loop inside another. In seconds.
#define SONG_SECONDS_MAX	7200.0
#define BACKGROUND_MAX		256
// The times round a song has to come back to a row as it was. One that slides its volume or tempo a little each time may
// never.
#define ROUNDS_MAX		4
// Points, for the places kept as parts of the width: a place of 3 dB steps makes less than this no difference.
#define GAIN_SAME		1e-4

// The effects that keep a parameter for a later 0, by the memory they share.
enum {
	MEM_PORTA_UP, MEM_PORTA_DOWN, MEM_TONE_PORTA, MEM_VOL_SLIDE, MEM_FINE_PORTA_UP, MEM_FINE_PORTA_DOWN,
	MEM_X_FINE_UP, MEM_X_FINE_DOWN, MEM_FINE_VOL_UP, MEM_FINE_VOL_DOWN, MEM_OFFSET, MEM_ARPEGGIO, MEM_GLOBAL_SLIDE,
	MEM_PAN_SLIDE, MEM_RETRIG, MEM_TREMOR, MEM_CHANNEL_SLIDE, MEM_TEMPO, MEM_EXTENDED, MEM_VOLUME_COLUMN, MEM_COUNT
};

typedef struct {
	uint32_t tick;
	int on;
	int ended;		// past its last point
	int held;		// an IT's S77, S79, S7B: it stays at the value it had
	double value;
} EnvelopePlay;

// A note and the slot it sounds on.
typedef struct {
	int sounding;		// keyed on, and neither cut nor at its sample's end
	int key_on;		// this tick keys it on
	int slot;		// -1: none yet
	unsigned channel;
	unsigned sample;	// 1 the first; 0 none
	unsigned instrument;	// 1 the first; 0 none
	unsigned played;	// the cell's note, 0 to 119
	unsigned note;		// the one its sample plays: the instrument's map's
	double period;		// as the slides leave it
	int volume;		// 0 to 64
	int pan;		// 0 to MODULE_PAN_FULL
	int channel_volume;	// a background note's, as it was left
	int released;
	int fading;
	double fade;		// FADE_FULL down to 0
	EnvelopePlay env[ENV_COUNT];
	uint8_t nna;
	uint32_t offset;	// the point it is keyed on from
	unsigned vibrato_at;	// its sample's own vibrato: ticks since the key on, and how long it has grown
	unsigned vibrato_grown;
	double left_points;	// points until its sample ends, when it plays once
	uint16_t pitch;		// what the slot has
	double left, right;
	uint32_t keyed;		// the order of its key on
} Voice;

typedef struct {
	Voice voice;
	unsigned instrument;
	int pan;		// the channel's, for the notes that set none
	int volume;		// IT's channel volume
	uint8_t memory[MEM_COUNT];
	double porta_target;	// 0: none
	unsigned porta_speed;
	unsigned vibrato_speed, vibrato_depth, vibrato_at, vibrato_wave;
	int vibrato_fine;
	unsigned tremolo_speed, tremolo_depth, tremolo_at, tremolo_wave;
	unsigned panbrello_speed, panbrello_depth, panbrello_at, panbrello_wave;
	int retrig_at;
	unsigned tremor_at;
	int tremor_off;
	unsigned high_offset;
	unsigned loop_row, loop_left;
	unsigned delay;		// the tick a delayed note plays at, 0 none
	// What this tick's effects put on the voice.
	double period_add;	// vibrato
	double semitones;	// arpeggio, over the pitch the slides leave
	double arpeggio;	// arpeggio, as a period of its own; 0: none
	int arpeggio_silent;
	double volume_add;	// tremolo
	double pan_add;		// panbrello
} Channel;

// An event before its level is worked out: the levels wait for the gain the whole song takes.
typedef struct {
	SongEvent event;
	double left, right;
} DraftEvent;

// A sample's points as the bank has them.
typedef struct {
	int made;
	uint32_t start, count;
	uint32_t loop_start;	// SONG_NO_LOOP_COPY: it plays once
	double peak;		// 0.0 to 1.0
} Body;

typedef struct {
	const char *path;
	const Module *m;
	unsigned voices_max;
	Sf2 *bank;
	size_t points_cap, samples_cap, zones_cap;
	Song *song;
	Body *bodies;
	DraftEvent *drafts;
	size_t draft_count, draft_cap;
	Channel channels[MODULE_CHANNELS_MAX];
	Voice background[BACKGROUND_MAX];
	unsigned background_count;
	int slot_used[SCSP_SONG_VOICES_MAX];
	uint32_t slot_freed[SCSP_SONG_VOICES_MAX];
	unsigned slots;
	uint32_t keyed;
	double time;		// samples
	size_t once_draft;	// where a play without the loop ends, when the song's first time round isn't all it has; or 0
	double once_time;
	double tick_length;
	double loudest;		// the most a side's voices add up to in a tick, at full scale 1.0, or one voice's gain when it
				// is more: TL has no level over its 0
	unsigned speed, tempo;
	int global_volume;
	unsigned order, row, pattern;
	unsigned refused;
	int failed;
	// What the row asks of the next.
	int jump_order, break_row, loop_to;
	unsigned pattern_delay, tick_delay;
} Player;

static int
fail(Player *p, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "satasset: %s: ", p->path);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	p->failed = 1;
	return 1;
}

// An error at the row being played.
static int
fail_row(Player *p, unsigned channel, const char *fmt, ...)
{
	va_list ap;
	p->failed = 1;
	if (p->refused++ >= REFUSED_SHOWN) {
		return 1;
	}
	fprintf(stderr, "satasset: %s: order %u, pattern %u, row %u, channel %u: ", p->path, p->order, p->pattern, p->row,
		channel + 1);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	return 1;
}

static int
grow(void **items, size_t *cap, size_t need, size_t size)
{
	size_t want = *cap ? *cap : 256;
	if (need <= *cap) {
		return 0;
	}
	while (want < need) {
		want *= 2;
	}
	void *q = realloc(*items, want * size);
	if (!q) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	*items = q;
	*cap = want;
	return 0;
}

// Why an effect stops the build, by the format's own name for it.
static const char *
refused_why(ModuleKind kind, const ModuleCell *c)
{
	const unsigned x = c->raw_param >> 4;

	if (kind == MODULE_S3M || kind == MODULE_IT) {
		switch (c->raw_effect) {
		case 'S':
			switch (x) {
			case 0x1: return "glissando: a slide in semitones isn't carried";
			case 0x2: return "a finetune set in a pattern isn't carried: set it in the sample";
			case 0x9: return "surround and the sound controls aren't carried: a slot has no opposite phase";
			case 0xA: return "stereo control isn't carried";
			case 0xF: return "the loop's inversion isn't carried: a slot's sample doesn't change while it plays";
			default: return "not an S command the song format carries";
			}
		case 'X': return "surround isn't carried: a slot has no opposite phase";
		case 'Z': return "a MIDI macro drives a filter, and a slot has none";
		default: return "not an effect the song format carries";
		}
	}
	switch (c->raw_effect) {
	case 'E':
		switch (x) {
		case 0x0: return "the Amiga's filter isn't carried: a slot has none";
		case 0x3: return "glissando: a slide in semitones isn't carried";
		case 0x5: return "a finetune set in a pattern isn't carried: set it in the sample";
		default: return "the loop's inversion isn't carried: a slot's sample doesn't change while it plays";
		}
	case 'F': return "speed 0 stops the song: a song stops when the game stops it";
	default: return "not an effect the song format carries";
	}
}

static const ModuleSample *
sample_of(const Player *p, unsigned number)
{
	return (number >= 1 && number <= p->m->samples) ? &p->m->sample[number - 1] : NULL;
}

static const ModuleInstrument *
instrument_of(const Player *p, unsigned number)
{
	return (p->m->has_instruments && number >= 1 && number <= p->m->instruments) ? &p->m->instrument[number - 1] : NULL;
}

// ProTracker's periods. With no finetune they are its three octaves', whole as a file has them; with one, the first octave's
// for it, halved for each octave over. Each is what libopenmpt plays (measured).
static double
mod_period(unsigned note, int finetune)
{
	static const uint16_t periods[36] = {
		856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
		214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113
	};
	// By the file's four bits: 0 to 7, then -8 to -1.
	static const uint16_t tuned[16][12] = {
		{ 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453 },
		{ 850, 802, 757, 715, 674, 637, 601, 567, 535, 505, 477, 450 },
		{ 844, 796, 752, 709, 670, 632, 597, 563, 532, 502, 474, 447 },
		{ 838, 791, 746, 704, 665, 628, 592, 559, 528, 498, 470, 444 },
		{ 832, 785, 741, 699, 660, 623, 588, 555, 524, 495, 467, 441 },
		{ 826, 779, 736, 694, 655, 619, 584, 551, 520, 491, 463, 437 },
		{ 820, 774, 730, 689, 651, 614, 580, 547, 516, 487, 460, 434 },
		{ 814, 768, 725, 684, 646, 610, 575, 543, 513, 484, 457, 431 },
		{ 907, 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480 },
		{ 900, 850, 802, 757, 715, 675, 636, 601, 567, 535, 505, 477 },
		{ 894, 844, 796, 752, 709, 670, 632, 597, 563, 532, 502, 474 },
		{ 887, 838, 791, 746, 704, 665, 628, 592, 559, 528, 498, 470 },
		{ 881, 832, 785, 741, 699, 660, 623, 588, 555, 524, 494, 467 },
		{ 875, 826, 779, 736, 694, 655, 619, 584, 551, 520, 491, 463 },
		{ 868, 820, 774, 730, 689, 651, 614, 580, 547, 516, 487, 460 },
		{ 862, 814, 768, 725, 684, 646, 610, 575, 543, 513, 484, 457 }
	};
	const unsigned octave = note / 12, row = octave < 4 ? 0 : (octave > 6 ? 2 : octave - 4);
	double period = ldexp(periods[row * 12 + note % 12], (int)row + 4 - (int)octave);
	if (finetune != 0) {
		period = ldexp(tuned[finetune & 15][note % 12], 4 - (int)octave);
	}
	return period < MOD_PERIOD_LEAST ? MOD_PERIOD_LEAST : period;
}

// FastTracker 2's Amiga periods: a table of the eighths of a semitone, and half way between two of them.
static double
xm_period(double note)
{
	// From a semitone under C; each is what libopenmpt plays, and all but six of them the format's description's (D and D
	// sharp's differ by 1 to 3 in it).
	static const uint16_t periods[105] = {
		907, 900, 894, 887, 881, 875, 868, 862, 856, 850, 844, 838, 832, 826, 820, 814, 808, 802, 796, 791, 785, 779, 774, 768,
		762, 757, 752, 746, 741, 736, 730, 725, 720, 715, 709, 704, 699, 694, 689, 684, 678, 675, 670, 665, 660, 655, 651, 646,
		640, 636, 632, 628, 623, 619, 614, 610, 604, 601, 597, 592, 588, 584, 580, 575, 570, 567, 563, 559, 555, 551, 547, 543,
		538, 535, 532, 528, 524, 520, 516, 513, 508, 505, 502, 498, 494, 491, 487, 484, 480, 477, 474, 470, 467, 463, 460, 457,
		453, 450, 447, 443, 440, 437, 434, 431, 428
	};
	// The note nearest under or over: a finetune of -128 is the table's first.
	const double octave = floor((note + 0.0) / 12.0 + 1e-9);
	const double at = (note - 12.0 * octave) * 8.0 + 8.0;
	const unsigned i = (unsigned)at;
	const double period = periods[i] + (periods[i + 1 < 105 ? i + 1 : i] - periods[i]) * (at - i);
	return ldexp(period, 6 - (int)octave);
}

// The period of a note on a sample.
static double
note_period(const Player *p, const ModuleSample *s, unsigned note)
{
	double semitones = (double)note - NOTE_MIDDLE;

	if (p->m->kind == MODULE_MOD) {
		return PORTA_UNIT * mod_period(note, s->finetune);
	}
	if (p->m->kind == MODULE_XM) {
		// FastTracker 2 tunes in 16ths of a semitone: the eighths a byte has over it are dropped (measured).
		semitones += s->relative_note + floor(s->finetune / 8.0) / 16.0;
		if (!p->m->linear) {
			return xm_period(semitones + NOTE_MIDDLE);
		}
		return OCTAVE * 6.0 - SEMITONE * semitones - OCTAVE * log2(s->rate / RATE_MIDDLE);
	}
	if (p->m->kind == MODULE_S3M) {
		static const uint16_t periods[12] = { 1712, 1616, 1524, 1440, 1356, 1280, 1208, 1140, 1076, 1016, 960, 907 };
		return floor(ldexp(periods[note % 12], 5 - (int)(note / 12)) * RATE_MIDDLE / s->rate);
	}
	if (p->m->linear) {
		return OCTAVE * 6.0 - SEMITONE * semitones - OCTAVE * log2(s->rate / RATE_MIDDLE);
	}
	return PERIOD_MIDDLE * pow(2.0, -semitones / 12.0) * RATE_MIDDLE / s->rate;
}

// The rate a period plays at, in Hz.
static double
period_rate(const Player *p, double period)
{
	if (p->m->linear) {
		return RATE_MIDDLE * pow(2.0, (OCTAVE * 6.0 - period) / OCTAVE);
	}
	if (period < PERIOD_LEAST) {
		period = PERIOD_LEAST;
	}
	return (p->m->kind == MODULE_MOD ? AMIGA_CLOCK * PORTA_UNIT : RATE_MIDDLE * PERIOD_MIDDLE) / period;
}

// A sample's points into the bank, once: its loop's first point again after its last, as a slot reads it at LEA
// (ST-077-R2 p. 38). A loop there and back is written out, going forward: how a slot turns at the ends of its
// alternating loop (LPCTL 3) isn't measured on the console.
static int
body_make(Player *p, unsigned number)
{
	const ModuleSample *s = sample_of(p, number);
	Body *b = &p->bodies[number - 1];
	const int loops = (s->loop != LOOP_NONE);
	const uint32_t length = s->loop_end - s->loop_start;
	uint32_t count = loops ? s->loop_end : s->count;
	// There and back an XM plays both of the loop's ends twice, and an IT the last twice and the first once (measured: a
	// turn is 2 lengths, and 2 less 1).
	const uint32_t turned = (p->m->kind == MODULE_IT) ? 1 : 0;

	if (b->made) {
		return 0;
	}
	if (s->stereo) {
		return fail(p, "sample %u (%s) is stereo: a slot plays one channel; save it mono", number, s->name);
	}
	if (s->sustain_loop) {
		return fail(p, "sample %u (%s) has a loop until its key off: a slot's loop doesn't change while it plays", number,
			s->name);
	}
	if (s->loop == LOOP_PINGPONG) {
		count += length - turned;
	}
	if (loops) {
		count++;
	}
	if (count > SONG_SLOT_POINTS_MAX) {
		return fail(p, "sample %u (%s): %u points%s; a slot reaches 65,536 (LSA and LEA are 16-bit, ST-077-R2 p. 37)", number,
			s->name, (unsigned)count, s->loop == LOOP_PINGPONG ? " with its loop back" : "");
	}
	const uint32_t start = p->bank->points;
	if (grow((void **)&p->bank->points_owned, &p->points_cap, (size_t)start + count, sizeof(int16_t)) != 0) {
		p->failed = 1;
		return 1;
	}
	int16_t *to = p->bank->points_owned + start;
	const uint32_t once = loops ? s->loop_end : s->count;
	int most = 0;
	memcpy(to, s->points, once * sizeof(int16_t));
	if (s->loop == LOOP_PINGPONG) {
		for (uint32_t k = 0; k < length - turned; k++) {
			to[once + k] = s->points[s->loop_end - 1 - k];
		}
	}
	if (loops) {
		to[count - 1] = s->points[s->loop_start];
	}
	for (uint32_t k = 0; k < once; k++) {
		most = abs(to[k]) > most ? abs(to[k]) : most;
	}
	b->made = 1;
	b->start = start;
	b->count = count;
	b->loop_start = loops ? s->loop_start : SONG_NO_LOOP_COPY;
	b->peak = most / 32768.0;
	p->bank->points = start + count;
	p->bank->data = p->bank->points_owned;
	return 0;
}

// The zone that plays a sample from a point, or -1. From inside the loop, the loop turned to start there is another
// sample: a slot's loop starts at its SA at the earliest.
static long
zone_of(Player *p, unsigned number, uint32_t offset)
{
	const ModuleSample *s = sample_of(p, number);
	SongZone z;

	if (body_make(p, number) != 0) {
		return -1;
	}
	const Body *b = &p->bodies[number - 1];
	const int loops = (b->loop_start != SONG_NO_LOOP_COPY);
	memset(&z, 0, sizeof(z));
	z.start = b->start;
	z.count = b->count;
	z.skip = offset;
	z.sample = number - 1;
	z.loop_copy = loops ? b->start + b->loop_start : SONG_NO_LOOP_COPY;
	z.control = (uint16_t)((loops ? SONG_CONTROL_LOOP : 0) | (s->bits == 8 ? SONG_CONTROL_PCM8B : 0));
	z.eg_attack = SONG_EG_ATTACK_FASTEST;
	z.eg_release = SONG_EG_RELEASE_FASTEST;
	if (loops && offset > b->loop_start) {
		// Its points: the loop from offset to its end, then from its start, one turn, and the first again. Found by its
		// place in the loop: skip names it until it is made.
		const uint32_t turn = b->count - 1 - b->loop_start;
		for (size_t i = 0; i < p->song->zone_count; i++) {
			const SongZone *o = &p->song->zones[i];
			if (o->sample == z.sample && o->skip == 0 && o->count == turn + 1 && o->start != b->start &&
			    memcmp(p->bank->data + o->start, p->bank->data + b->start + offset, (b->count - 1 - offset) * 2) == 0 &&
			    memcmp(p->bank->data + o->start + (b->count - 1 - offset), p->bank->data + b->start + b->loop_start,
			    (offset - b->loop_start) * 2) == 0) {
				return (long)i;
			}
		}
		const uint32_t start = p->bank->points;
		if (grow((void **)&p->bank->points_owned, &p->points_cap, (size_t)start + turn + 1, sizeof(int16_t)) != 0) {
			p->failed = 1;
			return -1;
		}
		int16_t *data = p->bank->points_owned;
		for (uint32_t k = 0; k <= turn; k++) {
			data[start + k] = data[b->start + b->loop_start + (offset - b->loop_start + k) % turn];
		}
		p->bank->data = data;
		p->bank->points = start + turn + 1;
		z.start = start;
		z.count = turn + 1;
		z.skip = 0;
		z.loop_copy = start;
		z.lsa = 0;
	} else {
		z.lsa = (uint16_t)(loops ? b->loop_start - offset : 0);
	}
	z.lea = (uint16_t)(z.count - 1 - z.skip);
	for (size_t i = 0; i < p->song->zone_count; i++) {
		const SongZone *o = &p->song->zones[i];
		if (o->start == z.start && o->skip == z.skip) {
			return (long)i;
		}
	}
	if (grow((void **)&p->song->zones, &p->zones_cap, p->song->zone_count + 1, sizeof(SongZone)) != 0) {
		p->failed = 1;
		return -1;
	}
	p->song->zones[p->song->zone_count] = z;
	return (long)p->song->zone_count++;
}

static DraftEvent *
draft(Player *p, const Voice *v, uint8_t op)
{
	if (grow((void **)&p->drafts, &p->draft_cap, p->draft_count + 1, sizeof(DraftEvent)) != 0) {
		p->failed = 1;
		return NULL;
	}
	DraftEvent *d = &p->drafts[p->draft_count++];
	memset(d, 0, sizeof(*d));
	d->event.time = (uint32_t)llrint(p->time);
	d->event.op = op;
	if (v) {
		d->event.voice = (uint8_t)v->slot;
		d->event.track = (uint16_t)v->channel;
	}
	return d;
}

// The voice's note ends now: its slot keyed off.
static void
voice_stop(Player *p, Voice *v)
{
	if (v->sounding && !v->key_on) {
		draft(p, v, SCSP_SONG_OP_KEY_OFF);
	}
	v->sounding = 0;
	v->key_on = 0;
}

static void
slot_free(Player *p, Voice *v)
{
	if (v->slot >= 0) {
		p->slot_used[v->slot] = 0;
		p->slot_freed[v->slot] = ++p->keyed;
		v->slot = -1;
	}
}

// A slot for a voice that has none: the free one that ended longest ago, a new one, or the oldest background note's.
static int
slot_take(Player *p, Voice *v)
{
	int best = -1;
	for (unsigned i = 0; i < p->slots; i++) {
		if (!p->slot_used[i] && (best < 0 || p->slot_freed[i] < p->slot_freed[best])) {
			best = (int)i;
		}
	}
	if (best < 0 && p->slots < p->voices_max) {
		best = (int)p->slots++;
	}
	if (best < 0) {
		Voice *oldest = NULL;
		for (unsigned i = 0; i < p->background_count; i++) {
			Voice *b = &p->background[i];
			if (b->slot >= 0 && (!oldest || b->keyed < oldest->keyed)) {
				oldest = b;
			}
		}
		if (!oldest) {
			return fail_row(p, v->channel, "more channels than voices: the music has %u of the SCSP's slots", p->voices_max);
		}
		best = oldest->slot;
		oldest->sounding = 0;	// the key on takes its slot: no key off of its own
		oldest->slot = -1;
		p->song->stolen++;
	}
	p->slot_used[best] = 1;
	v->slot = best;
	return 0;
}

static void
voice_release(Player *p, Voice *v)
{
	const ModuleInstrument *in = instrument_of(p, v->instrument);
	const ModuleKind kind = p->m->kind;

	v->released = 1;
	if (kind == MODULE_XM) {
		// With no volume envelope the key off is silence; with one, the note fades from here.
		if (!in || !in->env[ENV_VOLUME].on) {
			v->volume = 0;
		}
		v->fading = 1;
	} else if (in) {
		const ModuleEnvelope *e = &in->env[ENV_VOLUME];
		if (!v->env[ENV_VOLUME].on || e->loop) {
			v->fading = 1;
		}
	}
	// An IT with samples alone: its key off ends a sample's sustain loop, and there is none here (measured: the note goes on).
}

// The new note action: the channel's note goes on by itself and leaves the channel for the new one, or ends.
static void
voice_background(Player *p, Channel *c)
{
	Voice *v = &c->voice;

	if (!v->sounding || v->nna == NNA_CUT || p->background_count == BACKGROUND_MAX) {
		return;
	}
	Voice *b = &p->background[p->background_count++];
	*b = *v;
	b->channel_volume = c->volume;
	if (v->nna == NNA_OFF) {
		voice_release(p, b);
	} else if (v->nna == NNA_FADE) {
		b->fading = 1;
	}
	v->sounding = 0;
	v->slot = -1;
}

// IT's duplicate check: the channel's notes that are the new one's note, sample or instrument again.
static void
duplicates(Player *p, unsigned channel, unsigned instrument, unsigned note, unsigned sample)
{
	for (unsigned i = 0; i <= p->background_count; i++) {
		Voice *b = i < p->background_count ? &p->background[i] : &p->channels[channel].voice;
		const ModuleInstrument *in = instrument_of(p, b->instrument);
		if (!b->sounding || b->channel != channel || !in || in->dct == DCT_NONE || b->instrument != instrument ||
		    (in->dct == DCT_NOTE && b->played != note) || (in->dct == DCT_SAMPLE && b->sample != sample)) {
			continue;
		}
		if (in->dca == DCA_CUT) {
			voice_stop(p, b);
		} else if (in->dca == DCA_OFF) {
			voice_release(p, b);
		} else {
			b->fading = 1;
		}
	}
}

static void
envelopes_start(const Player *p, Voice *v, int again)
{
	const ModuleInstrument *in = instrument_of(p, v->instrument);
	for (unsigned k = 0; k < ENV_COUNT; k++) {
		const int carry = in && in->env[k].carry && again;
		if (!carry) {
			v->env[k].tick = 0;
			v->env[k].ended = 0;
		}
		v->env[k].on = in && in->env[k].on;
		v->env[k].held = 0;
	}
}

// The volume and the place a cell's instrument puts back.
static void
instrument_defaults(const Player *p, Channel *c, const ModuleSample *s, const ModuleInstrument *in, unsigned note)
{
	Voice *v = &c->voice;

	c->tremor_off = 0;
	if (s) {
		v->volume = s->volume;
		if (s->pan != MODULE_PAN_NONE) {
			c->pan = s->pan;
		} else if (in && in->pan != MODULE_PAN_NONE) {
			c->pan = in->pan;
		}
	}
	if (in && in->pan_separation != 0) {
		const int pan = c->pan + ((int)note - in->pan_centre) * in->pan_separation / 2;
		v->pan = pan < 0 ? 0 : (pan > MODULE_PAN_FULL ? MODULE_PAN_FULL : pan);
	} else {
		v->pan = c->pan;
	}
	(void)p;
}

static int
is_tone_porta(const ModuleCell *cell)
{
	return cell->effect == FX_TONE_PORTA || cell->effect == FX_TONE_PORTA_VOL || cell->volume == VOL_TONE_PORTA;
}

// The offset a note's cell starts its sample at.
static uint32_t
note_offset(Player *p, Channel *c, const ModuleCell *cell, const ModuleSample *s, int *silent)
{
	*silent = 0;
	if (cell->effect != FX_OFFSET) {
		return 0;
	}
	const uint32_t offset = ((uint32_t)c->high_offset << 16) | (uint32_t)c->memory[MEM_OFFSET] << 8;
	const uint32_t end = s->loop != LOOP_NONE ? s->loop_end : s->count;
	if (offset < end) {
		return offset;
	}
	// Past the end (measured): an XM's note is silent; an IT's starts over, or with its old effects at the end; a MOD's and
	// an S3M's looped sample goes on in its loop.
	if (p->m->kind == MODULE_IT) {
		*silent = p->m->old_effects && s->loop == LOOP_NONE;
		return (p->m->old_effects && s->loop != LOOP_NONE) ? s->loop_start : 0;
	}
	if (p->m->kind == MODULE_XM || s->loop == LOOP_NONE) {
		*silent = 1;
		return 0;
	}
	return s->loop_start;
}

// Plays a cell's note, instrument and volume column, at the row's first tick or at its note delay's.
static void
cell_play(Player *p, unsigned number, const ModuleCell *cell)
{
	Channel *c = &p->channels[number];
	Voice *v = &c->voice;
	const ModuleKind kind = p->m->kind;
	const unsigned before = c->instrument;

	if (cell->instrument != 0) {
		c->instrument = cell->instrument;
	}
	const ModuleInstrument *in = instrument_of(p, c->instrument);
	int note = cell->note >= 1 && cell->note <= MODULE_NOTES ? cell->note - 1 : -1;
	int asked = note;	// the note as the cell has it, before the instrument's map
	unsigned sample = c->instrument;
	if (note >= 0 && p->m->has_instruments) {
		sample = in ? in->sample[note] : 0;
		note = in ? in->note[note] : note;
	}
	const ModuleSample *s = sample_of(p, note >= 0 ? sample : v->sample);

	if (note < 0 && cell->note == NOTE_NONE && cell->instrument != 0) {
		// An instrument alone puts its volume back; an XM's and an IT's start its envelopes again.
		const unsigned now = p->m->has_instruments ? (in ? in->sample[v->played] : 0) : c->instrument;
		if (v->sounding && now != v->sample && now != 0) {
			if (kind == MODULE_IT) {
				note = asked = (int)v->played;
				sample = now;
				s = sample_of(p, sample);
				note = in ? in->note[v->played] : note;
			} else {
				fail_row(p, number, "instrument %u without a note, over instrument %u's: a slot's sample doesn't change while "
					"it plays", (unsigned)cell->instrument, before);
			}
		} else if (v->sounding || kind != MODULE_IT) {
			instrument_defaults(p, c, s, in, v->played);
			if (kind == MODULE_XM) {
				v->released = 0;
				v->fading = 0;
				v->fade = FADE_FULL;
				envelopes_start(p, v, 0);
			}
		}
	}
	if (note >= 0 && is_tone_porta(cell) && v->sounding && s) {
		// The slide's target, with no key on.
		c->porta_target = note_period(p, sample_of(p, v->sample), (unsigned)note);
		v->note = (unsigned)note;
		if (cell->instrument != 0) {
			instrument_defaults(p, c, s, in, (unsigned)asked);
			if (kind == MODULE_XM) {
				v->released = 0;
				v->fading = 0;
				v->fade = FADE_FULL;
				envelopes_start(p, v, 0);
			}
		}
	} else if (note >= 0 && s && s->count != 0) {
		int silent = 0;
		const uint32_t offset = note_offset(p, c, cell, s, &silent);
		if (kind == MODULE_IT && p->m->has_instruments) {
			duplicates(p, number, c->instrument, (unsigned)asked, sample);
			voice_background(p, c);
		}
		if (silent) {
			voice_stop(p, v);
		} else {
			const int volume = v->volume;
			const int again = v->instrument == c->instrument;
			v->sounding = 1;
			v->key_on = 1;
			v->channel = number;
			v->sample = sample;
			v->instrument = c->instrument;
			v->played = (unsigned)asked;
			v->note = (unsigned)note;
			v->period = note_period(p, s, (unsigned)note);
			v->offset = offset;
			v->released = 0;
			v->fading = 0;
			v->fade = FADE_FULL;
			v->nna = in ? in->nna : NNA_CUT;
			v->vibrato_at = 0;
			v->vibrato_grown = 0;
			if (cell->instrument != 0) {
				instrument_defaults(p, c, s, in, (unsigned)asked);
			} else {
				v->volume = volume;
				v->pan = c->pan;
			}
			envelopes_start(p, v, again);
			c->porta_target = 0.0;
			if (c->vibrato_wave < 4) {
				c->vibrato_at = 0;
			}
			if (c->tremolo_wave < 4) {
				c->tremolo_at = 0;
			}
			c->retrig_at = kind == MODULE_XM ? -1 : 0;
			c->tremor_at = 0;
			c->pan_add = 0.0;
			c->panbrello_at = 0;
		}
	} else if (note >= 0) {
		// A note with no sample: what sounded stops.
		voice_stop(p, v);
	} else if (cell->note == NOTE_CUT) {
		voice_stop(p, v);
	} else if (cell->note == NOTE_OFF && v->sounding) {
		voice_release(p, v);
	} else if (cell->note == NOTE_FADE && v->sounding) {
		v->fading = 1;
	}
	if (cell->volume == VOL_SET) {
		v->volume = cell->volume_value;
	} else if (cell->volume == VOL_PAN) {
		c->pan = v->pan = cell->volume_value;
		c->pan_add = 0.0;
	}
}

// A parameter, or the memory's when it is 0.
static unsigned
remembered(Channel *c, unsigned memory, unsigned x)
{
	if (x != 0) {
		c->memory[memory] = (uint8_t)x;
	}
	return c->memory[memory];
}

static int
clamp(int v, int least, int most)
{
	return v < least ? least : (v > most ? most : v);
}

static void
period_slide(const Player *p, Voice *v, double by)
{
	v->period += by;
	if (!p->m->linear && v->period < PERIOD_LEAST) {
		v->period = PERIOD_LEAST;
	}
	if (p->m->kind == MODULE_MOD) {
		v->period = v->period < MOD_PERIOD_LEAST * PORTA_UNIT ? MOD_PERIOD_LEAST * PORTA_UNIT :
			(v->period > MOD_PERIOD_MOST * PORTA_UNIT ? MOD_PERIOD_MOST * PORTA_UNIT : v->period);
	}
}

static void
tone_porta(Channel *c)
{
	Voice *v = &c->voice;
	const double by = c->porta_speed * PORTA_UNIT;

	if (c->porta_target == 0.0 || !v->sounding) {
		return;
	}
	if (v->period < c->porta_target) {
		v->period = v->period + by < c->porta_target ? v->period + by : c->porta_target;
	} else {
		v->period = v->period - by > c->porta_target ? v->period - by : c->porta_target;
	}
}

// A slide of the S3M's and the IT's form (D, N, P, W): x0 up and 0y down on every tick but the first, xF up and Fy down
// once, on the first. Returns the change; *fast: the slide's S3M flag.
static int
slide_s3m(unsigned x, int first, int fast, ModuleKind kind)
{
	const int up = (int)(x >> 4), down = (int)(x & 15);

	if (down == 15 && up != 0) {
		return first ? up : 0;
	}
	if (up == 15 && down != 0) {
		return first ? -down : 0;
	}
	if (first && !fast) {
		return 0;
	}
	if (down == 0) {
		return up;
	}
	if (up == 0 || kind == MODULE_S3M) {
		return -down;
	}
	return 0;
}

// The MOD's and the XM's: up when it has an up.
static int
slide_mod(unsigned x, int first)
{
	if (first) {
		return 0;
	}
	return (x >> 4) ? (int)(x >> 4) : -(int)(x & 15);
}

// A waveform, -1.0 to 1.0, at a place of its 64 points: 0 the sine, 1 the ramp, 2 the square. The ramp goes up in a MOD and
// an XM and down in the others, from 0 or in an IT from its most, and an IT's square is over 0 (measured).
static double
wave(ModuleKind kind, unsigned type, unsigned at)
{
	at %= WAVE_POINTS;
	switch (type & 3) {
	case 0:
		return sin(2.0 * 3.14159265358979323846 * at / WAVE_POINTS);
	case 1:
		if (kind == MODULE_IT) {
			return 1.0 - at / 32.0;
		}
		return (kind == MODULE_S3M ? -1.0 : 1.0) * (at < 32 ? at / 32.0 : at / 32.0 - 2.0);
	default:
		return at < 32 ? 1.0 : (kind == MODULE_IT ? 0.0 : -1.0);
	}
}

// The vibrato's place on the period now, in whole units: a depth of 1 moves it 8 each way, an IT's 4, or 8 with its old
// effects and the other way round, by tables of 127 and of 64 (measured, by format).
static double
vibrato_now(const Player *p, const Channel *c)
{
	const ModuleKind kind = p->m->kind;
	const double w = wave(kind, c->vibrato_wave, c->vibrato_at);
	const double fine = c->vibrato_fine ? 4.0 : 1.0;

	if (kind != MODULE_IT) {
		double of_127 = rint(127.0 * w);
		if ((c->vibrato_wave & 3) == 1) {
			// The ramp goes by 4s: 0 to 124, then -127 to -3.
			const int at = 4 * (int)(c->vibrato_at % WAVE_POINTS);
			of_127 = (kind == MODULE_S3M ? -1.0 : 1.0) * (at < 128 ? at : at - 255);
		}
		return trunc(of_127 * c->vibrato_depth / (16.0 * fine));
	}
	double by = trunc(rint(64.0 * w) * c->vibrato_depth / ((p->m->old_effects ? 8.0 : 16.0) * fine));
	if (p->m->linear && fabs(by) >= 16.0) {
		by = 4.0 * trunc(by / 4.0);	// an IT's linear slides are in 16ths of a semitone past the first
	}
	return p->m->old_effects ? by : -by;
}

// How each format moves its vibrato (measured): a MOD's rests on the row's first tick; an XM's and an S3M's stay where they
// are on it; an IT's moves on every tick before it is heard, but the first with its old effects.
static void
vibrato_tick(const Player *p, Channel *c, int first)
{
	const ModuleKind kind = p->m->kind;

	if (kind == MODULE_IT) {
		if (!first || !p->m->old_effects) {
			c->vibrato_at += c->vibrato_speed;
		}
		c->period_add = vibrato_now(p, c);
		return;
	}
	if (!first || kind != MODULE_MOD) {
		c->period_add = vibrato_now(p, c);
	}
	if (!first) {
		c->vibrato_at += c->vibrato_speed;
	}
}

static void
tremolo_tick(const Player *p, Channel *c, int first)
{
	const ModuleKind kind = p->m->kind;
	double w = wave(kind, c->tremolo_wave, c->tremolo_at);

	if ((kind == MODULE_MOD || kind == MODULE_XM) && (c->tremolo_wave & 3) == 1) {
		// ProTracker turns the ramp round by the vibrato's place and not by its own, and FastTracker 2 after it (measured).
		const unsigned at = c->tremolo_at % WAVE_POINTS;
		w = (at & 31) / 32.0;
		w = c->vibrato_at % WAVE_POINTS >= 32 ? 1.0 - w : w;
		w = at < 32 ? w : -w;
	}
	if (!first || kind != MODULE_MOD) {
		c->volume_add = (kind == MODULE_MOD || kind == MODULE_XM) ? trunc(4.0 * c->tremolo_depth * w)
			: 2.0 * c->tremolo_depth * w;
	}
	if (!first || (kind == MODULE_IT && !p->m->old_effects)) {
		c->tremolo_at += c->tremolo_speed;
	}
}

// The arpeggio's pitch at a tick, its semitones over the note 0 on the first (all measured). An IT's are over the pitch the
// slides left; an S3M's over the note as the cell gave it; an XM's go to the nearest note, but on the first; a MOD's to its
// table's, up from the pitch it has, and past the table's end it is silent.
static void
arpeggio(const Player *p, Channel *c, unsigned semitones)
{
	const Voice *v = &c->voice;
	const ModuleSample *s = sample_of(p, v->sample);

	if (!v->sounding || !s) {
		return;
	}
	if (p->m->kind == MODULE_IT) {
		c->semitones = semitones;
	} else if (p->m->kind == MODULE_S3M) {
		c->arpeggio = note_period(p, s, v->note + semitones);
	} else if (p->m->kind == MODULE_MOD) {
		unsigned note = MOD_NOTE_FIRST;
		while (note < MOD_NOTE_LAST && note_period(p, s, note) > v->period) {
			note++;
		}
		if (note + semitones > MOD_NOTE_LAST) {
			c->arpeggio_silent = 1;
		} else {
			c->arpeggio = note_period(p, s, note + semitones);
		}
	} else if (semitones != 0) {
		unsigned best = 0;
		for (unsigned note = 1; note < MODULE_NOTES; note++) {
			if (fabs(note_period(p, s, note) - v->period) < fabs(note_period(p, s, best) - v->period)) {
				best = note;
			}
		}
		c->arpeggio = note_period(p, s, best + semitones);
	}
}

static double
panbrello_wave(unsigned type, unsigned at)
{
	at %= 4 * WAVE_POINTS;
	switch (type & 3) {
	case 0:
		return sin(2.0 * 3.14159265358979323846 * at / (4 * WAVE_POINTS));
	case 1:
		return 1.0 - at / 128.0;
	default:
		return at < 128 ? 1.0 : 0.0;
	}
}

static void
retrig(Player *p, Channel *c, unsigned x)
{
	static const int adds[16] = { 0, -1, -2, -4, -8, -16, 0, 0, 0, 1, 2, 4, 8, 16, 0, 0 };
	Voice *v = &c->voice;
	const unsigned how = x >> 4;
	int volume = v->volume;

	if (!v->sounding && v->sample == 0) {
		return;
	}
	volume += adds[how];
	if (how == 6) {
		volume = volume * 2 / 3;
	} else if (how == 7) {
		volume /= 2;
	} else if (how == 14) {
		volume = volume * 3 / 2;
	} else if (how == 15) {
		volume *= 2;
	}
	v->volume = clamp(volume, 0, VOLUME_MAX);
	v->sounding = 1;
	v->key_on = 1;
	v->offset = 0;
	(void)p;
}

// When a note is played again (measured): each format counts its ticks in its own way, and goes on counting over the rows.
static void
retrig_tick(Player *p, Channel *c, unsigned x, int with_note)
{
	const int every = (x & 15) ? (int)(x & 15) : 1;

	switch (p->m->kind) {
	case MODULE_XM:
		// The note's own tick is the first counted when it has the effect; a row's without one isn't.
		c->retrig_at = with_note ? 1 : c->retrig_at + 1;
		if (c->retrig_at >= every && !with_note) {
			c->retrig_at = 0;
			retrig(p, c, x);
		}
		break;
	case MODULE_S3M:
		if (c->retrig_at != 0 && c->retrig_at % every == 0) {
			retrig(p, c, x);
		}
		c->retrig_at++;
		break;
	default:
		// An IT's counts down, and plays the note again at once when nothing was counting. A note that ended stays so.
		if (with_note) {
			c->retrig_at = every;
		} else if (c->retrig_at <= 0) {
			c->retrig_at = every;
			if (c->voice.sounding) {
				retrig(p, c, x);
			}
		}
		c->retrig_at--;
		break;
	}
}

static void
channel_slide_volume(Player *p, Channel *c, unsigned x, int first)
{
	Voice *v = &c->voice;
	int by;

	if (p->m->kind == MODULE_MOD || p->m->kind == MODULE_XM) {
		by = slide_mod(x, first);
	} else {
		// D0F and DF0 slide on every tick, the first too (measured).
		by = slide_s3m(x, first, p->m->fast_slides || x == 0x0F || x == 0xF0, p->m->kind);
	}
	v->volume = clamp(v->volume + by, 0, VOLUME_MAX);
}

static void
volume_column(Player *p, Channel *c, const ModuleCell *cell, int first)
{
	Voice *v = &c->voice;
	const int it = (p->m->kind == MODULE_IT);
	unsigned x = cell->volume_value;

	switch (cell->volume) {
	case VOL_SLIDE_UP:
	case VOL_SLIDE_DOWN:
	case VOL_FINE_UP:
	case VOL_FINE_DOWN: {
		const int fine = (cell->volume == VOL_FINE_UP || cell->volume == VOL_FINE_DOWN);
		if (it) {
			x = remembered(c, MEM_VOLUME_COLUMN, x);
		}
		if (fine == first) {
			const int up = (cell->volume == VOL_SLIDE_UP || cell->volume == VOL_FINE_UP);
			v->volume = clamp(v->volume + (up ? (int)x : -(int)x), 0, VOLUME_MAX);
		}
		break;
	}
	case VOL_VIBRATO_SPEED:
		if (first && x != 0) {
			c->vibrato_speed = x;
		}
		break;
	case VOL_VIBRATO:
		if (first && x != 0) {
			c->vibrato_depth = x;
		}
		c->vibrato_fine = 0;
		vibrato_tick(p, c, first);
		break;
	case VOL_PAN_LEFT:
	case VOL_PAN_RIGHT:
		if (!first) {
			c->pan = v->pan = clamp(v->pan + (cell->volume == VOL_PAN_LEFT ? -(int)x : (int)x), 0, MODULE_PAN_FULL);
		}
		break;
	case VOL_TONE_PORTA:
		if (first) {
			if (x != 0) {
				c->porta_speed = x;
			}
		} else {
			tone_porta(c);
		}
		break;
	case VOL_PORTA_UP:
	case VOL_PORTA_DOWN:
		x = remembered(c, MEM_PORTA_DOWN, x);
		if (!first) {
			period_slide(p, v, (cell->volume == VOL_PORTA_UP ? -1.0 : 1.0) * x * PORTA_UNIT);
		}
		break;
	default:
		break;
	}
}

// S3M's and IT's E and F: Ex and Fx fine, E and F of FEh and FDh... EFh-type parameters: Fx once, Ex once and a quarter.
static void
porta_s3m(const Player *p, Voice *v, unsigned x, double sign, int first)
{
	if (x >= 0xF0) {
		if (first) {
			period_slide(p, v, sign * (x & 15) * PORTA_UNIT);
		}
	} else if (x >= 0xE0) {
		if (first) {
			period_slide(p, v, sign * (x & 15));
		}
	} else if (!first) {
		period_slide(p, v, sign * x * PORTA_UNIT);
	}
}

static void
note_action(Player *p, unsigned number, unsigned x)
{
	Voice *v = &p->channels[number].voice;

	if (x <= 2) {
		for (unsigned i = 0; i < p->background_count; i++) {
			Voice *b = &p->background[i];
			if (b->channel != number || !b->sounding) {
				continue;
			}
			if (x == 0) {
				voice_stop(p, b);
			} else if (x == 1) {
				voice_release(p, b);
			} else {
				b->fading = 1;
			}
		}
	} else if (x <= 6) {
		v->nna = (uint8_t)(x - 3);
	} else if (x <= 12) {
		v->env[(x - 7) / 2].on = (x - 7) & 1;
		v->env[(x - 7) / 2].held = !((x - 7) & 1);
	}
}

// The S3M's and the IT's memories: what an effect with no parameter takes again.
static unsigned
param_s3m(Player *p, Channel *c, const ModuleCell *cell)
{
	const int s3m = (p->m->kind == MODULE_S3M);
	unsigned memory;

	switch (cell->effect) {
	case FX_VOL_SLIDE:
	case FX_VIBRATO_VOL:
	case FX_TONE_PORTA_VOL:
		memory = MEM_VOL_SLIDE;
		break;
	case FX_PORTA_UP:
	case FX_PORTA_DOWN:
		memory = MEM_PORTA_DOWN;
		break;
	case FX_TREMOR:
		memory = MEM_TREMOR;
		break;
	case FX_ARPEGGIO:
		memory = MEM_ARPEGGIO;
		break;
	case FX_RETRIG:
		memory = MEM_RETRIG;
		break;
	default:
		return cell->param;
	}
	// Scream Tracker 3 has one memory for all of these.
	return remembered(c, s3m ? MEM_VOL_SLIDE : memory, cell->param);
}

// What the row's effect does at a tick; the first is 0.
static void
effect_tick(Player *p, unsigned number, const ModuleCell *cell, unsigned tick, int repeated)
{
	Channel *c = &p->channels[number];
	Voice *v = &c->voice;
	const ModuleKind kind = p->m->kind;
	const int s3m = (kind == MODULE_S3M || kind == MODULE_IT);
	const int first = (tick == 0);
	unsigned x = cell->param;

	if (s3m && !repeated) {
		x = param_s3m(p, c, cell);
	} else if (s3m && x == 0) {
		x = param_s3m(p, c, cell);
	}
	switch (cell->effect) {
	case FX_ARPEGGIO: {
		unsigned at = tick % 3;
		if (kind == MODULE_XM && !first) {
			at = (p->speed - tick) % 3;	// FastTracker 2 counts its ticks down (measured)
		}
		arpeggio(p, c, at == 0 ? 0 : (at == 1 ? x >> 4 : x & 15));
		break;
	}
	case FX_PORTA_UP:
	case FX_PORTA_DOWN: {
		const double sign = (cell->effect == FX_PORTA_UP) ? -1.0 : 1.0;
		if (s3m) {
			porta_s3m(p, v, x, sign, first);
		} else {
			if (kind == MODULE_XM) {
				x = remembered(c, cell->effect == FX_PORTA_UP ? MEM_PORTA_UP : MEM_PORTA_DOWN, x);
			}
			if (!first) {
				period_slide(p, v, sign * x * PORTA_UNIT);
			}
		}
		break;
	}
	case FX_FINE_PORTA_UP:
	case FX_FINE_PORTA_DOWN:
	case FX_X_FINE_PORTA_UP:
	case FX_X_FINE_PORTA_DOWN: {
		const int up = (cell->effect == FX_FINE_PORTA_UP || cell->effect == FX_X_FINE_PORTA_UP);
		const int fine = (cell->effect == FX_FINE_PORTA_UP || cell->effect == FX_FINE_PORTA_DOWN);
		if (first) {
			if (kind == MODULE_XM) {
				x = remembered(c, fine ? (up ? MEM_FINE_PORTA_UP : MEM_FINE_PORTA_DOWN) : (up ? MEM_X_FINE_UP : MEM_X_FINE_DOWN), x);
			}
			period_slide(p, v, (up ? -1.0 : 1.0) * x * (fine ? PORTA_UNIT : 1.0));
		}
		break;
	}
	case FX_TONE_PORTA:
		if (first) {
			if (x != 0) {
				c->porta_speed = x;
				if (kind == MODULE_IT && !p->m->compatible_porta) {
					c->memory[MEM_PORTA_DOWN] = (uint8_t)x;
				}
			} else if (kind == MODULE_IT && !p->m->compatible_porta) {
				c->porta_speed = c->memory[MEM_PORTA_DOWN];
			}
		} else {
			tone_porta(c);
		}
		break;
	case FX_VIBRATO:
	case FX_FINE_VIBRATO:
		if (first) {
			if (x >> 4) {
				c->vibrato_speed = x >> 4;
			}
			if (x & 15) {
				c->vibrato_depth = x & 15;
				c->vibrato_fine = (cell->effect == FX_FINE_VIBRATO);
			}
		}
		vibrato_tick(p, c, first);
		break;
	case FX_TONE_PORTA_VOL:
	case FX_VIBRATO_VOL:
	case FX_VOL_SLIDE:
		if (kind == MODULE_XM) {
			x = remembered(c, MEM_VOL_SLIDE, x);
		}
		if (cell->effect == FX_TONE_PORTA_VOL && !first) {
			tone_porta(c);
		} else if (cell->effect == FX_VIBRATO_VOL) {
			vibrato_tick(p, c, first);
		}
		channel_slide_volume(p, c, x, first);
		break;
	case FX_TREMOLO:
		if (first) {
			if (x >> 4) {
				c->tremolo_speed = x >> 4;
			}
			if (x & 15) {
				c->tremolo_depth = x & 15;
			}
		}
		tremolo_tick(p, c, first);
		break;
	case FX_PAN:
		if (first) {
			c->pan = v->pan = (int)x;
			c->pan_add = 0.0;
		}
		break;
	case FX_JUMP:
		if (first) {
			p->jump_order = (int)x;
			p->break_row = 0;
		}
		break;
	case FX_BREAK:
		if (first) {
			p->break_row = (int)x;
		}
		break;
	case FX_VOLUME:
		if (first) {
			v->volume = clamp((int)x, 0, VOLUME_MAX);
		}
		break;
	case FX_SPEED:
		if (first) {
			p->speed = x;
		}
		break;
	case FX_TEMPO:
		if (kind == MODULE_IT) {
			x = remembered(c, MEM_TEMPO, x);
			if (x < 0x20) {
				if (!first) {
					const int by = (x >> 4) ? (int)(x & 15) : -(int)(x & 15);
					p->tempo = (unsigned)clamp((int)p->tempo + by, 32, 255);
				}
				break;
			}
		}
		if (first) {
			p->tempo = x;
		}
		break;
	case FX_GLOBAL_VOLUME:
		if (first) {
			p->global_volume = (int)x;
		}
		break;
	case FX_GLOBAL_SLIDE:
		x = remembered(c, MEM_GLOBAL_SLIDE, x);
		// An XM's volume is 64 at the most, where this is 128.
		p->global_volume = clamp(p->global_volume + (kind == MODULE_XM ? 2 * slide_mod(x, first)
			: slide_s3m(x, first, 0, kind)), 0, GLOBAL_MAX);
		break;
	case FX_KEY_OFF:
		if (tick == x && v->sounding) {
			voice_release(p, v);
		}
		break;
	case FX_ENV_POSITION:
		if (first) {
			v->env[ENV_VOLUME].tick = x;
			v->env[ENV_VOLUME].ended = 0;
		}
		break;
	case FX_PAN_SLIDE:
		x = remembered(c, MEM_PAN_SLIDE, x);
		if (kind == MODULE_XM) {
			c->pan = v->pan = clamp(v->pan + slide_mod(x, first), 0, MODULE_PAN_FULL);
		} else {
			// Its x goes left; a step is a 64th of the width.
			c->pan = v->pan = clamp(v->pan - 4 * slide_s3m(x, first, 0, kind), 0, MODULE_PAN_FULL);
		}
		break;
	case FX_RETRIG:
		if (kind == MODULE_XM) {
			unsigned kept = c->memory[MEM_RETRIG];
			if (x & 0xF0) {
				kept = (kept & 0x0F) | (x & 0xF0);
			}
			if (x & 0x0F) {
				kept = (kept & 0xF0) | (x & 0x0F);
			}
			c->memory[MEM_RETRIG] = (uint8_t)kept;
			x = kept;
		}
		retrig_tick(p, c, x, first && cell->note != NOTE_NONE && !repeated);
		break;
	case FX_RETRIG_PLAIN:
		// ProTracker's plays it again on a row's first tick too, when the row has no note (measured).
		if (x != 0 && tick % x == 0 && (tick != 0 || (kind == MODULE_MOD && cell->note == NOTE_NONE))) {
			retrig(p, c, 0);
		}
		break;
	case FX_TREMOR: {
		if (kind == MODULE_XM) {
			x = remembered(c, MEM_TREMOR, x);
		}
		// Its counts are one more than its digits say, but an IT's without its old effects. FastTracker 2's rests on the row's
		// first tick, and leaves the note as it was at its end (measured).
		const unsigned more = (kind != MODULE_IT || p->m->old_effects) ? 1 : 0;
		const unsigned on = (x >> 4) + more ? (x >> 4) + more : 1, off = (x & 15) + more ? (x & 15) + more : 1;
		if (kind != MODULE_XM || !first) {
			c->tremor_off = c->tremor_at % (on + off) >= on;
			c->tremor_at++;
		}
		break;
	}
	case FX_CHANNEL_VOLUME:
		if (first) {
			c->volume = (int)x;
		}
		break;
	case FX_CHANNEL_SLIDE:
		x = remembered(c, MEM_CHANNEL_SLIDE, x);
		c->volume = clamp(c->volume + slide_s3m(x, first, 0, kind), 0, VOLUME_MAX);
		break;
	case FX_PANBRELLO:
		if (first) {
			if (x >> 4) {
				c->panbrello_speed = x >> 4;
			}
			if (x & 15) {
				c->panbrello_depth = x & 15;
			}
		}
		// Four times slower than the vibrato, and it stays when it ends (measured).
		c->pan_add = panbrello_wave(c->panbrello_wave, c->panbrello_at) * c->panbrello_depth * 8.0;
		c->panbrello_at += c->panbrello_speed;
		break;
	case FX_FINE_VOL_UP:
	case FX_FINE_VOL_DOWN: {
		const int up = (cell->effect == FX_FINE_VOL_UP);
		if (first) {
			if (kind == MODULE_XM) {
				x = remembered(c, up ? MEM_FINE_VOL_UP : MEM_FINE_VOL_DOWN, x);
			}
			v->volume = clamp(v->volume + (up ? (int)x : -(int)x), 0, VOLUME_MAX);
		}
		break;
	}
	case FX_VIBRATO_WAVE:
	case FX_TREMOLO_WAVE:
	case FX_PANBRELLO_WAVE:
		if (first) {
			if (s3m && (x & 3) == 3) {
				fail_row(p, number, "effect %c%02X: a random waveform isn't carried", cell->raw_effect, cell->raw_param);
			}
			if (cell->effect == FX_VIBRATO_WAVE) {
				c->vibrato_wave = x;
			} else if (cell->effect == FX_TREMOLO_WAVE) {
				c->tremolo_wave = x;
			} else {
				c->panbrello_wave = x;
			}
		}
		break;
	case FX_TICK_DELAY:
		if (first && !repeated) {
			p->tick_delay += x;
		}
		break;
	case FX_PATTERN_LOOP:
		if (first && !repeated) {
			if (x == 0) {
				c->loop_row = p->row;
			} else if (c->loop_left == 0) {
				c->loop_left = x;
				p->loop_to = (int)c->loop_row;
			} else if (--c->loop_left != 0) {
				p->loop_to = (int)c->loop_row;
			} else if (s3m) {
				c->loop_row = p->row + 1;
			}
		}
		break;
	case FX_NOTE_CUT:
		if (kind == MODULE_IT && x == 0) {
			x = 1;
		}
		if (tick == x && !(kind == MODULE_S3M && x == 0)) {
			if (s3m) {
				voice_stop(p, v);
			} else {
				v->volume = 0;
			}
		}
		break;
	case FX_PATTERN_DELAY:
		if (first && !repeated && p->pattern_delay == 0) {
			p->pattern_delay = x;
		}
		break;
	case FX_NOTE_ACTION:
		if (first) {
			note_action(p, number, x);
		}
		break;
	case FX_HIGH_OFFSET:
		if (first) {
			c->high_offset = x;
		}
		break;
	default:
		break;
	}
}

// An envelope's value at its tick, between its points.
static double
envelope_value(const ModuleEnvelope *e, uint32_t tick)
{
	unsigned i = 0;
	while (i + 1 < e->count && e->points[i + 1].tick <= tick) {
		i++;
	}
	if (i + 1 >= e->count) {
		return e->points[i].value;
	}
	const double a = e->points[i].tick, b = e->points[i + 1].tick;
	return e->points[i].value + (e->points[i + 1].value - e->points[i].value) * (tick - a) / (b - a);
}

static void
envelope_advance(const Player *p, const ModuleEnvelope *e, EnvelopePlay *at, int released)
{
	const int it = (p->m->kind == MODULE_IT);

	if (!it) {
		if (e->sustain && !released && at->tick == e->points[e->sustain_start].tick) {
			return;
		}
		at->tick++;
		if (e->loop && at->tick == e->points[e->loop_end].tick) {
			at->tick = e->points[e->loop_start].tick;
		}
	} else {
		at->tick++;
		if (e->sustain && !released) {
			if (at->tick > e->points[e->sustain_end].tick) {
				at->tick = e->points[e->sustain_start].tick;
			}
		} else if (e->loop && at->tick > e->points[e->loop_end].tick) {
			at->tick = e->points[e->loop_start].tick;
		}
	}
	if (at->tick > e->points[e->count - 1].tick) {
		at->tick = e->points[e->count - 1].tick;
		at->ended = 1;
	}
}

// The sample's own vibrato (an XM's instrument's, an IT's sample's), in 64ths of a semitone up. All of it measured: the
// waveforms by their number, that an XM's moves before it is heard and an IT's after, and how each grows to its depth: an
// XM's over its sweep's ticks while its key is on, an IT's by its rate's 256ths a tick.
static double
own_vibrato(const Player *p, Voice *v, const ModuleSample *s, const ModuleInstrument *in)
{
	const int xm = (p->m->kind == MODULE_XM);
	const unsigned type = xm ? (in ? in->vibrato_type : 0) : s->vibrato_type;
	const unsigned speed = xm ? (in ? in->vibrato_speed : 0) : s->vibrato_speed;
	const unsigned depth = xm ? (in ? in->vibrato_depth : 0) : s->vibrato_depth;
	const unsigned sweep = xm ? (in ? in->vibrato_sweep : 0) : s->vibrato_sweep;
	double deep = depth, w;

	if (depth == 0) {
		return 0.0;
	}
	if (xm) {
		if (v->vibrato_grown < sweep && !v->released) {
			v->vibrato_grown++;
		}
		deep = v->vibrato_grown < sweep ? (double)depth * v->vibrato_grown / sweep : depth;
	} else {
		v->vibrato_grown += sweep;
		deep = v->vibrato_grown >> 8 < depth ? v->vibrato_grown >> 8 : depth;
	}
	v->vibrato_at += xm ? speed : 0;
	const unsigned at = v->vibrato_at & 255;
	v->vibrato_at += xm ? 0 : speed;
	switch (type) {
	case 0:
		w = rint(64.0 * sin(2.0 * 3.14159265358979323846 * at / 256.0));
		break;
	case 1:
		w = xm ? (at < 128 ? 64.0 : -64.0) : 64.0 - at / 2.0;
		break;
	case 2:
		w = xm ? (at < 128 ? -(at / 2.0) : 128.0 - at / 2.0) : (at < 128 ? 64.0 : 0.0);
		break;
	default:
		w = at <= 128 ? at / 2.0 : at / 2.0 - 128.0;
		break;
	}
	return trunc(w * deep / 64.0);
}

// A voice's tick into the song: its pitch and level now, with the channel's effects when it is still the channel's.
static void
voice_out(Player *p, Voice *v, const Channel *c, double *sum_left, double *sum_right)
{
	const ModuleSample *s = sample_of(p, v->sample);
	const ModuleInstrument *in = instrument_of(p, v->instrument);
	const ModuleKind kind = p->m->kind;

	if (!v->sounding) {
		return;
	}
	// The envelopes, and what they leave.
	double values[ENV_COUNT] = { 64.0, 0.0, 0.0 };
	for (unsigned k = 0; k < ENV_COUNT && in; k++) {
		if (v->env[k].on && in->env[k].count != 0) {
			values[k] = v->env[k].value = envelope_value(&in->env[k], v->env[k].tick);
			const int over = v->env[k].ended;
			if (k == ENV_VOLUME && kind == MODULE_IT && over) {
				// An IT's note fades once its volume envelope is over, and ends when it is over at 0.
				if (values[k] == 0.0) {
					voice_stop(p, v);
					return;
				}
				v->fading = 1;
			}
			envelope_advance(p, &in->env[k], &v->env[k], v->released);
		} else if (v->env[k].held && in->env[k].on) {
			values[k] = v->env[k].value;
		}
	}
	if (v->fading && in) {
		v->fade -= in->fadeout;
		if (v->fade <= 0.0) {
			v->fade = 0.0;
			voice_stop(p, v);
			return;
		}
	}
	// The level and the place.
	double volume = v->volume + (c ? c->volume_add : 0.0);
	volume = volume < 0.0 ? 0.0 : (volume > VOLUME_MAX ? VOLUME_MAX : volume);
	double gain = volume / 64.0 * (c ? c->volume : v->channel_volume) / 64.0 * p->global_volume / 128.0;
	gain *= s->global_volume / 64.0 * (in ? in->global_volume / 128.0 : 1.0) * values[ENV_VOLUME] / 64.0 * v->fade / FADE_FULL;
	if (c && (c->tremor_off || c->arpeggio_silent)) {
		gain = 0.0;
	}
	double pan = v->pan + (c ? c->pan_add : 0.0);
	pan = pan < 0.0 ? 0.0 : (pan > MODULE_PAN_FULL ? MODULE_PAN_FULL : pan);
	pan += values[ENV_PAN] * (PAN_CENTRE - fabs(pan - PAN_CENTRE)) / 32.0;
	if (kind == MODULE_XM && pan > PAN_BYTE_MAX) {
		pan = PAN_BYTE_MAX;	// its place is a byte: never all the way right
	}
	pan /= MODULE_PAN_FULL;
	// An XM's two sides keep the power, the others' add up to the same.
	const double left = gain * (kind == MODULE_XM ? sqrt(1.0 - pan) : 1.0 - pan);
	const double right = gain * (kind == MODULE_XM ? sqrt(pan) : pan);
	// The pitch.
	double period = v->period;
	if (c) {
		if (c->arpeggio != 0.0) {
			period = c->arpeggio;
		} else if (p->m->linear) {
			period -= SEMITONE * c->semitones;
		} else {
			period *= pow(2.0, -c->semitones / 12.0);
		}
		period += c->period_add;
	}
	const double own = own_vibrato(p, v, s, in);
	period -= kind == MODULE_XM ? own : 0.0;
	const double bend = values[ENV_PITCH] * SEMITONE / 2.0 + (kind == MODULE_IT ? own : 0.0);
	const double step = period_rate(p, period) * pow(2.0, bend / OCTAVE) / SCSP_RATE;
	uint32_t clamped = 0;
	const uint16_t pitch = song_pitch_word(step, &clamped);

	if (v->key_on) {
		const long zone = zone_of(p, v->sample, v->offset);
		if (zone < 0) {
			v->sounding = 0;
			return;
		}
		if (v->slot < 0 && slot_take(p, v) != 0) {
			v->sounding = 0;
			return;
		}
		DraftEvent *d = draft(p, v, SCSP_SONG_OP_KEY_ON);
		if (!d) {
			return;
		}
		d->event.zone = (uint16_t)zone;
		d->event.pitch = pitch;
		d->event.step = step;
		d->left = v->left = left;
		d->right = v->right = right;
		v->key_on = 0;
		v->keyed = ++p->keyed;
		v->left_points = s->loop == LOOP_NONE ? (double)(s->count - v->offset) : HUGE_VAL;
		p->song->pitch_clamped += clamped;
	} else {
		if (pitch != v->pitch) {
			DraftEvent *d = draft(p, v, SCSP_SONG_OP_PITCH);
			if (d) {
				d->event.pitch = pitch;
				d->event.step = step;
			}
		}
		// A change under GAIN_SAME isn't said, and left and right stay as the slot has them: small steps add up to one.
		if (fabs(left - v->left) > GAIN_SAME || fabs(right - v->right) > GAIN_SAME) {
			DraftEvent *d = draft(p, v, SCSP_SONG_OP_LEVEL);
			if (d) {
				d->left = v->left = left;
				d->right = v->right = right;
			}
		}
	}
	v->pitch = pitch;
	*sum_left += left * p->bodies[v->sample - 1].peak;
	*sum_right += right * p->bodies[v->sample - 1].peak;
	p->loudest = left > p->loudest ? left : p->loudest;
	p->loudest = right > p->loudest ? right : p->loudest;
	v->left_points -= step * p->tick_length;
	if (v->left_points <= 0.0) {
		v->sounding = 0;	// the slot stops by itself at LEA
	}
}

static const ModuleCell *
cell_at(const Player *p, unsigned channel)
{
	static const ModuleCell empty = { 0 };
	if (p->pattern >= p->m->patterns) {
		return &empty;
	}
	const ModulePattern *pattern = &p->m->pattern[p->pattern];
	return p->row < pattern->rows ? &pattern->cells[p->row * p->m->channels + channel] : &empty;
}

static void
tick_play(Player *p, unsigned tick, int repeated)
{
	const Module *m = p->m;
	const unsigned tempo = p->tempo;

	for (unsigned i = 0; i < m->channels; i++) {
		Channel *c = &p->channels[i];
		const ModuleCell *cell = cell_at(p, i);
		c->period_add = 0.0;
		c->semitones = 0.0;
		c->arpeggio = 0.0;
		c->arpeggio_silent = 0;
		c->volume_add = 0.0;
		if (cell->effect != FX_TREMOR && m->kind != MODULE_XM) {
			c->tremor_off = 0;
		}
		if (tick == 0 && !repeated) {
			if (cell->effect == FX_REFUSED) {
				fail_row(p, i, "effect %c%02X: %s", cell->raw_effect, cell->raw_param, refused_why(m->kind, cell));
			}
			if (m->surround[i] && cell->note >= 1 && cell->note <= MODULE_NOTES) {
				fail_row(p, i, "the channel is in surround, which isn't carried: a slot has no opposite phase");
			}
			if (cell->effect == FX_OFFSET) {
				remembered(c, MEM_OFFSET, cell->param);
			}
			c->delay = 0;
			if (cell->effect == FX_NOTE_DELAY) {
				c->delay = cell->param == 0 && m->kind == MODULE_IT ? 1 : cell->param;
				if (cell->param == 0 && m->kind == MODULE_S3M) {
					c->delay = DELAY_NEVER;	// SD0 leaves its note out (measured)
				}
			}
			if (c->delay == 0) {
				cell_play(p, i, cell);
			}
		} else if (c->delay != 0 && tick == c->delay && !repeated) {
			cell_play(p, i, cell);
		}
		volume_column(p, c, cell, tick == 0);
		effect_tick(p, i, cell, tick, repeated);
	}
	double left = 0.0, right = 0.0;
	// A MOD's new tempo is the next tick's (measured).
	p->tick_length = TICK_SECONDS * SCSP_RATE / (m->kind == MODULE_MOD ? tempo : p->tempo);
	for (unsigned i = 0; i < p->background_count;) {
		Voice *b = &p->background[i];
		voice_out(p, b, NULL, &left, &right);
		if (!b->sounding) {
			slot_free(p, b);
			*b = p->background[--p->background_count];
		} else {
			i++;
		}
	}
	for (unsigned i = 0; i < m->channels; i++) {
		Channel *c = &p->channels[i];
		if (m->muted[i]) {
			c->voice.sounding = 0;
			c->voice.key_on = 0;
		}
		voice_out(p, &c->voice, c, &left, &right);
	}
	p->loudest = left > p->loudest ? left : p->loudest;
	p->loudest = right > p->loudest ? right : p->loudest;
	p->time += p->tick_length;
}

// A row as it was in one of the song's times round, the first time it was played in it.
typedef struct {
	uint64_t state;
	size_t draft;		// where in the drafts it begins
	double time;
} RowTurn;

// What each row of the orders was in each. In all of them and not in the last alone: an IT's old notes can leave the slots
// of a channel swapped at every other one.
typedef struct {
	int played;		// since the last pattern loop over it
	unsigned round;		// the last time round it was played in, 1 the first; 0: none
	unsigned turns;
	RowTurn turn[ROUNDS_MAX];
} RowSeen;

#define HASH_START	14695981039346656037u

// FNV-1a, a word at a time.
static uint64_t
hash_add(uint64_t h, uint32_t v)
{
	return (h ^ v) * 1099511628211u;
}

// A note that sounds: its slot, and where it is in what changes it by itself.
static uint64_t
voice_state(const Voice *v)
{
	uint64_t h = HASH_START;
	h = hash_add(h, (uint32_t)v->slot);
	h = hash_add(h, v->channel);
	h = hash_add(h, v->sample);
	h = hash_add(h, v->instrument);
	h = hash_add(h, v->pitch);
	h = hash_add(h, (uint32_t)lrint(v->left * 4096.0));
	h = hash_add(h, (uint32_t)lrint(v->right * 4096.0));
	h = hash_add(h, (uint32_t)(v->released | v->fading << 1));
	h = hash_add(h, (uint32_t)lrint(v->fade));
	for (unsigned i = 0; i < ENV_COUNT; i++) {
		h = hash_add(h, v->env[i].on && !v->env[i].ended ? v->env[i].tick : 0);
	}
	return h;
}

// What a row is played with that the rows before it set: the speed, the tempo, the volumes, the places a later note takes
// and the notes that still sound, each on its slot. An XM's places aren't: each of its notes sets its own.
// Nor is where a tremolo's or a panbrello's wave is, which a song may never bring back to the same place: a channel whose
// wave goes on from note to note has it, the later times round, where it was in the last one written.
static uint64_t
state_of(const Player *p)
{
	uint64_t h = HASH_START, voices = 0;

	h = hash_add(h, p->speed);
	h = hash_add(h, p->tempo);
	h = hash_add(h, (uint32_t)p->global_volume);
	for (unsigned i = 0; i < p->m->channels; i++) {
		const Channel *c = &p->channels[i];
		h = hash_add(h, (uint32_t)c->volume);
		h = hash_add(h, p->m->kind == MODULE_XM ? 0 : (uint32_t)c->pan);
		voices += c->voice.sounding && c->voice.slot >= 0 ? voice_state(&c->voice) : 0;
	}
	// Added up: the background's notes are in no order.
	for (unsigned i = 0; i < p->background_count; i++) {
		voices += voice_state(&p->background[i]);
	}
	return hash_add(hash_add(h, (uint32_t)voices), (uint32_t)(voices >> 32));
}

// The order the song goes on from at order, past the marks that aren't patterns: -1 when there is none.
static int
order_next(const Player *p, int order)
{
	const Module *m = p->m;
	for (unsigned tries = 0; tries < 2u * m->orders + 2; tries++) {
		if (order >= m->orders || m->order[order] == ORDER_END) {
			order = m->restart;
			if (m->order[order] == ORDER_END) {
				return -1;
			}
			continue;
		}
		if (m->order[order] == ORDER_SKIP) {
			order++;
			continue;
		}
		return order;
	}
	return -1;
}

static unsigned
order_rows(const Player *p, int order)
{
	const unsigned pattern = p->m->order[order];
	return pattern < p->m->patterns ? p->m->pattern[pattern].rows : 64;
}

#define ROWS_MAX	1024

// Plays the module from its first row until it comes back to one as it was before: a song that ends at another tempo or
// volume than it starts with, or with a note that goes on over its start, isn't the same the second time, and goes on until
// it is. Returns the row it comes back to, or
// NULL.
static const RowTurn *
play(Player *p, RowSeen *seen)
{
	int order = order_next(p, 0);
	unsigned round = 1;

	if (order < 0) {
		fail(p, "it has no pattern in its orders");
		return NULL;
	}
	p->order = (unsigned)order;
	p->row = 0;
	for (;;) {
		RowSeen *here = &seen[p->order * ROWS_MAX + p->row];
		const uint64_t state = state_of(p);
		const int again = here->played || here->round < round;
		for (unsigned i = 0; again && i < here->turns; i++) {
			if (here->turn[i].state == state) {
				return &here->turn[i];
			}
		}
		if (here->played && here->round == ROUNDS_MAX) {
			fprintf(stderr, "satasset: warning: %s: it isn't the same in any two of its first %u times round: "
				"it goes on as the last\n", p->path, ROUNDS_MAX);
			return &here->turn[here->turns - 1];
		}
		if (here->played && here->round == round) {
			if (round++ == 1) {
				// Where it ends when it is played once.
				p->once_draft = p->draft_count;
				p->once_time = p->time;
			}
		}
		if (again && here->turns < ROUNDS_MAX) {
			RowTurn *turn = &here->turn[here->turns++];
			turn->state = state;
			turn->draft = p->draft_count;
			turn->time = p->time;
		}
		here->round = round;
		here->played = 1;
		p->pattern = p->m->order[p->order];
		p->jump_order = p->break_row = p->loop_to = -1;
		p->pattern_delay = p->tick_delay = 0;
		for (unsigned turn = 0; turn <= p->pattern_delay; turn++) {
			for (unsigned tick = 0; tick < p->speed + p->tick_delay; tick++) {
				tick_play(p, tick, turn != 0);
			}
		}
		for (unsigned i = 0; p->m->kind == MODULE_MOD && i < p->m->channels; i++) {
			// A MOD's note delayed past its row isn't played, but its period is what the channel goes on with (measured).
			Channel *c = &p->channels[i];
			const ModuleCell *cell = cell_at(p, i);
			if (c->delay >= p->speed && cell->note != NOTE_NONE && c->voice.sounding) {
				c->voice.period = note_period(p, sample_of(p, c->voice.sample), cell->note - 1u);
			}
		}
		if (p->time > SONG_SECONDS_MAX * SCSP_RATE) {
			fail(p, "it doesn't end: over two hours, at order %u, row %u", p->order, p->row);
			return NULL;
		}
		if (p->loop_to >= 0) {
			// A pattern loop goes over its rows again: they aren't the song's coming back.
			for (unsigned r = (unsigned)p->loop_to; r <= p->row; r++) {
				seen[p->order * ROWS_MAX + r].played = 0;
			}
			p->row = (unsigned)p->loop_to;
			continue;
		}
		if (p->jump_order >= 0 || p->break_row >= 0 || p->row + 1 >= order_rows(p, (int)p->order)) {
			order = order_next(p, p->jump_order >= 0 ? p->jump_order : (int)p->order + 1);
			p->row = p->break_row > 0 ? (unsigned)p->break_row : 0;
			if (p->row >= order_rows(p, order)) {
				p->row = 0;
			}
			p->order = (unsigned)order;
			for (unsigned i = 0; i < p->m->channels; i++) {
				p->channels[i].loop_row = 0;
				p->channels[i].loop_left = 0;
			}
		} else {
			p->row++;
		}
	}
}

// The voices that sound at the song's end: a note goes on over the loop when the next key on of its slot is its own
// channel's, as the tracker leaves it, and is keyed off when another's is or the slot isn't the channel's there.
static void
end_voices(Player *p, size_t loop_draft)
{
	for (unsigned i = 0; i < p->m->channels + p->background_count; i++) {
		Voice *v = i < p->m->channels ? &p->channels[i].voice : &p->background[i - p->m->channels];
		if (!v->sounding || v->slot < 0) {
			continue;
		}
		int keep = 1;
		for (size_t k = loop_draft; k < p->draft_count; k++) {
			const SongEvent *e = &p->drafts[k].event;
			if (e->op == SCSP_SONG_OP_KEY_ON && e->voice == v->slot) {
				keep = (e->track == v->channel);
				break;
			}
		}
		if (!keep) {
			voice_stop(p, v);
		}
	}
}

static void
mark_add(Song *song, uint8_t op, double time)
{
	SongEvent *e = &song->events[song->event_count++];
	memset(e, 0, sizeof(*e));
	e->time = (uint32_t)llrint(time);
	e->op = op;
}

// The drafts into the song's events: the levels at the song's one gain, those that don't change a slot's word left out,
// and the loop's place and a single play's end marked.
static int
events_make(Player *p, size_t loop_draft, double loop_time)
{
	Song *song = p->song;
	uint16_t level[SCSP_SONG_VOICES_MAX] = { 0 };
	double gain = 2.0;

	if (p->loudest * gain > 1.0) {
		gain = 1.0 / p->loudest;
	}
	song->events = malloc((p->draft_count + 2) * sizeof(SongEvent));
	if (!song->events) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	for (size_t i = 0; i <= p->draft_count; i++) {
		// The two marks, by their times: no event may fall between them.
		const int once_here = i == p->once_draft && p->once_time > 0.0;
		const int loop_here = i == loop_draft && loop_time > 0.0;
		if (once_here && !(loop_here && loop_time < p->once_time)) {
			mark_add(song, SCSP_SONG_OP_ONCE, p->once_time);
		}
		if (loop_here) {
			mark_add(song, SCSP_SONG_OP_LOOP, loop_time);
			// The song comes back here with its slots as the end leaves them: every level is said again.
			for (unsigned v = 0; v < SCSP_SONG_VOICES_MAX; v++) {
				level[v] = 0xFFFF;
			}
		}
		if (once_here && loop_here && loop_time < p->once_time) {
			mark_add(song, SCSP_SONG_OP_ONCE, p->once_time);
		}
		if (i == p->draft_count) {
			break;
		}
		SongEvent e = p->drafts[i].event;
		if (e.op == SCSP_SONG_OP_KEY_ON || e.op == SCSP_SONG_OP_LEVEL) {
			e.level = song_level_word(p->drafts[i].left * gain, p->drafts[i].right * gain);
			if (e.op == SCSP_SONG_OP_LEVEL && e.level == level[e.voice]) {
				continue;
			}
			level[e.voice] = e.level;
		}
		if (e.op == SCSP_SONG_OP_LEVEL || e.op == SCSP_SONG_OP_PITCH) {
			song->changes++;
		}
		song->events[song->event_count++] = e;
	}
	return 0;
}

int
module_song_build(const char *path, const Module *module, unsigned voices_max, Sf2 *bank, Song *song)
{
	Player *p = calloc(1, sizeof(Player));
	RowSeen *seen = calloc(((size_t)module->orders + 1) * ROWS_MAX, sizeof(RowSeen));
	unsigned tracks = 0;

	memset(song, 0, sizeof(*song));
	memset(bank, 0, sizeof(*bank));
	if (!p || !seen) {
		fprintf(stderr, "satasset: out of memory\n");
		free(p);
		free(seen);
		return 1;
	}
	p->path = path;
	p->m = module;
	p->voices_max = voices_max;
	p->bank = bank;
	p->song = song;
	p->speed = module->speed ? module->speed : 6;
	p->tempo = module->tempo >= 32 ? module->tempo : 125;
	p->global_volume = module->global_volume;
	p->bodies = calloc(module->samples ? module->samples : 1, sizeof(Body));
	bank->samples = calloc(module->samples ? module->samples : 1, sizeof(Sf2Sample));
	if (!p->bodies || !bank->samples) {
		fprintf(stderr, "satasset: out of memory\n");
		p->failed = 1;
	}
	for (unsigned i = 0; !p->failed && i < module->samples; i++) {
		// What song_lower names and works each sample's rate out from.
		snprintf(bank->samples[i].name, sizeof(bank->samples[i].name), "%.20s", module->sample[i].name);
		bank->samples[i].rate = (uint32_t)lrint(module->sample[i].rate);
	}
	bank->sample_count = module->samples;
	// The song's tracks: the module's channels, up to the last its patterns use.
	for (unsigned k = 0; k < module->patterns; k++) {
		const ModulePattern *pattern = &module->pattern[k];
		for (unsigned i = 0; i < (unsigned)pattern->rows * module->channels; i++) {
			const ModuleCell *c = &pattern->cells[i];
			if ((c->note || c->instrument || c->volume || c->raw_effect) && i % module->channels >= tracks) {
				tracks = i % module->channels + 1;
			}
		}
	}
	song->tracks = (uint16_t)(tracks ? tracks : 1);
	if (tracks > SCSP_SONG_TRACKS_MAX) {
		fail(p, "it uses channel %u; a song holds 32 (a bit each in the tracks' mask)", tracks);
	}
	for (unsigned i = 0; i < module->channels; i++) {
		Channel *c = &p->channels[i];
		c->voice.slot = -1;
		c->voice.channel = i;
		c->pan = c->voice.pan = module->pan[i];
		c->volume = module->volume[i];
	}
	for (unsigned i = 0; i < module->instruments && module->has_instruments; i++) {
		const ModuleInstrument *in = &module->instrument[i];
		if (in->filter || (in->env[ENV_PITCH].filter && in->env[ENV_PITCH].on)) {
			fail(p, "instrument %u (%s) sets a filter, and a slot has none", i + 1, in->name);
		}
		if (in->random) {
			fail(p, "instrument %u (%s) varies its volume or its place at random: it isn't carried", i + 1, in->name);
		}
	}
	const RowTurn *back = p->failed ? NULL : play(p, seen);
	if (p->refused > REFUSED_SHOWN) {
		fprintf(stderr, "satasset: %s: and %u more\n", path, p->refused - REFUSED_SHOWN);
	}
	int failed = p->failed || !back;
	if (!failed) {
		end_voices(p, back->draft);
		song->length = (uint32_t)llrint(p->time);
		song->once = (uint32_t)llrint(p->once_time);
		song->voices = (uint16_t)p->slots;
		song->voices_needed = song->voices;
		failed = p->failed || events_make(p, back->draft, back->time) != 0;
	}
	free(p->bodies);
	free(p->drafts);
	free(p);
	free(seen);
	if (failed) {
		song_free(song);
	}
	return failed;
}
