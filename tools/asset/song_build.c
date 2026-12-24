/**
 *    Name:         song_build.c
 *    Description:  satasset's song format, its conversion (#107): a .mid and its .sf2 into the key ons and key offs
 *                  Janus's 68000 driver plays, each note's zones, pitch, level and place worked out and each (note,
 *                  zone) a voice; and what changes a note while it sounds (#203): pitch bends, volume, expression
 *                  and pan as PITCH and LEVEL events, the sustain pedal as a later key off, each change reaching a
 *                  note's release too (#208). song.c lays the result out as the song image (scsp/song.h).
 *    Version:      0.6.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (0.6.0: 8-bit zones and zones that start inside a sample, for a module, #707); 22-12-2026 (song_lower: the zones' points at a lower rate, #974); 27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The rules are the song format's (docs/decisions.md), and sdk/tests/song_reference.py states them again from the
 *    files alone for the test: a change here is a change there. Written from the SMF 1.0 and SoundFont 2.01
 *    specifications and the SCSP's manual; no other converter's code was read.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "song_build.h"
#include <scsp/song.h>

// The SCSP's output rate: a slot at OCT 0, FNS 0 plays a source sample each output sample (ST-077-R2 p. 10, p. 73).
#define SCSP_RATE			44100
// The SMF's tempo when the file sets none: 120 quarters a minute (the SMF 1.0 specification).
#define SMF_TEMPO_DEFAULT		500000
#define MICROSECONDS			1000000
// MIDI's channels, keys' and controllers' top value (MIDI 1.0).
#define MIDI_CHANNELS			16
#define MIDI_MAX			127
// General MIDI's percussion is channel 10 (9 from 0); SoundFont players take its notes from bank 128.
#define MIDI_PERCUSSION_CHANNEL		9
#define SF2_PERCUSSION_BANK		128
// The controllers the format reads at a note-on (MIDI 1.0): bank select (MSB), volume, pan, expression, and the
// values a channel starts with (General MIDI's: volume 100, expression 127, pan the centre).
#define CC_BANK_SELECT			0
#define CC_VOLUME			7
#define CC_PAN				10
#define CC_EXPRESSION			11
#define VOLUME_DEFAULT			100
#define EXPRESSION_DEFAULT		127
#define PAN_CENTRE			64
// What changes a sounding note (#203, MIDI 1.0): the sustain pedal, down from 64 on; and the pitch bend's range,
// RPN 0 (pitch bend sensitivity) selected by RPN MSB and LSB and set by data entry, its MSB the semitones and its LSB
// the cents. General MIDI's range until RPN 0 sets one is 2 semitones; the bend is 14 bits, 8192 the centre.
#define CC_DATA_ENTRY_MSB		6
#define CC_DATA_ENTRY_LSB		38
#define CC_SUSTAIN			64
#define CC_RPN_LSB			100
#define CC_RPN_MSB			101
#define SUSTAIN_DOWN			64
#define RPN_BITS			7
#define RPN_PITCH_BEND_RANGE		0
#define RPN_NONE			0x3FFF
#define BEND_CENTRE			8192
#define BEND_SEMITONES_DEFAULT		2
#define CENTS_SEMITONE			100
// The most zones one note plays: a layered, stereo preset has a few; past this they are not played.
#define ZONES_MAX			32
// The SoundFont's pan: -500 the left, 500 the right, in 0.1 % (the SoundFont 2.01 specification, 8.1.2).
#define SF2_PAN_RANGE			500.0
// Cents in an octave, and the cents a semitone of scaleTuning 100 is.
#define CENTS_OCTAVE			1200.0
// OCT is a 4-bit two's complement, -8 to 7; FNS 10 bits, 1024 steps in the octave (ST-077-R2 p. 73).
#define OCT_MIN				(-8)
#define OCT_MAX				7
#define OCT_FIELD_MASK			0xF
#define OCT_SHIFT			11
#define FNS_ONE				1024
#define FNS_MAX				(FNS_ONE - 1)
// TL: each step 1/16 of the 6 dB its bit 4 halves the amplitude by (ST-077-R2 p. 72, Table 4.18), 255 the most.
#define TL_STEPS_PER_HALVING		16.0
#define TL_MAX				255
// The SoundFont's initialAttenuation is in centibels: 200 of them divide an amplitude by 10.
#define CENTIBELS_PER_DECADE		200.0
// DIPAN: 0 the centre; 0x01-0x0F take the left down 3 dB a step (the slot to the right), 0x11-0x1F the right
// down (to the left); 0x0F and 0x1F leave that side silent (ST-077-R2 p. 86, Table 4.28).
#define DIPAN_STEP_DB			3.0
#define DIPAN_STEPS_MAX			15
#define DIPAN_LEFT			0x10
// LPCTL's normal loop, in the control word's bits 6-5 (ST-077-R2 p. 38, Table 4.14).
#define CONTROL_LOOP			SONG_CONTROL_LOOP
// The .sf2's points are 16-bit.
#define POINT_SCALE			32768.0f
// A slot reaches LEA, a 16-bit count of samples from SA (ST-077-R2 p. 37).
#define SLOT_POINTS_MAX			SONG_SLOT_POINTS_MAX

// The volume envelope (#202), as the console runs it (docs/decisions.md, 26-11-2026): at rate R, with KRS FH (off,
// as satasset writes it) the attenuation moves a step every 2^(13 - R/2) samples for even R and 2/3 of the even rate
// below for odd R, 1FH as fast as 1EH; a whole fall, its 1024 steps, takes 1024 times that. A zone's attack, decay and
// release go to the rate whose length is nearest by ratio; the attack's lengths, from the key on to decay 1, are the
// console's (they aren't the steps' rule above 18H). Rate 00H never moves, so it is never chosen.
#define EG_RATE_FASTEST			0x1F
#define EG_RATE_FASTEST_FALL		0x1E
#define EG_STEPS			1024
#define EG_SLOWEST_SHIFT		13
#define EG_ODD_RATE			(2.0 / 3.0)
static const uint32_t eg_attack_samples[EG_RATE_FASTEST + 1] = {
	0, 359468, 267052, 178476, 133676, 89900, 67372, 44076, 33324, 22316, 16812, 11180, 8428, 5612, 4172, 2796,
	2108, 1404, 1044, 700, 528, 352, 266, 178, 134, 96, 76, 52, 40, 26, 20, 20
};
// The slot's $08 and $0A fields (ST-077-R2 p. 40-43; their places as sdk/sound/slot.h's): D1R in $08 bits 10-6 (D2R
// stays 0: the sustain holds, as the SoundFont's does), KRS in $0A bits 13-10, DL in bits 9-5.
#define EG_D1R_SHIFT			6
#define EG_KRS_SHIFT			10
#define EG_KRS_OFF			0xF
#define EG_DL_SHIFT			5
#define EG_DL_MAX			0x1F
// RR, the release's rate: $0A bits 4-0 (ST-077-R2 p. 41).
#define EG_RR_MASK			0x1F
// DL is the attenuation's top 5 bits: a step of it is 32 of the attenuation's. //? The attenuation's dB a step isn't
// measured: it is taken as a quarter of TL's (TL's 8 bits over the attenuation's 10, as one scale), so a DL step is
// 8 TL steps, 8 * 6.02 / 16 = 3.01 dB, 30.1 centibels.
#define EG_DL_CENTIBELS			(8.0 * 10.0 * 20.0 * log10(2.0) / TL_STEPS_PER_HALVING)

typedef struct {
	uint32_t tick;
	uint64_t elapsed;	// sum of ticks * tempo before this segment, in tick-microseconds
	uint32_t tempo;
} Segment;

typedef struct {
	uint32_t on, off;	// samples
	uint16_t track;
	uint8_t channel;
	uint16_t zone;
	uint16_t pitch, level;	// at the key on
	double step;		// what pitch rounds (pitch_step)
	uint16_t pitch_now, level_now;	// after the changes so far (#203)
	Sf2Zone src;		// the .sf2's zone, which a change works the pitch and level out from again
	uint32_t note;		// the note it belongs to
	int ended;		// its note ended: released, and the pedal up
	double release;		// samples from its key off to its release's end (#208): a whole fall at its zone's RR
	int stolen;
} Entry;

typedef struct {
	uint16_t track;
	uint8_t channel, key;
	int sounding;		// its key is down
	int held;		// its key is up and the sustain pedal holds it (#203)
} Note;

// A change of a sounding entry's pitch or level (#203).
typedef struct {
	uint32_t time;
	uint32_t entry;
	uint8_t op;		// SCSP_SONG_OP_PITCH or SCSP_SONG_OP_LEVEL
	uint16_t value;
	double step;		// what a PITCH's value rounds (pitch_step)
} Change;

// An edge's kind, in the order edges at the same time are taken: the key offs, then the key ons, then the changes,
// which reach an entry while its voice still sounds it, its release included (#208). So a change at the time its note
// ends reaches its release, and a voice another note takes at that time is not changed for the note it took it from.
enum { EDGE_OFF, EDGE_ON, EDGE_CHANGE };

typedef struct {
	uint32_t time;
	uint8_t kind;		// EDGE_OFF, EDGE_ON or EDGE_CHANGE
	uint32_t index;		// the entry, or for EDGE_CHANGE the change
} Edge;

// No voice: an entry not keyed on yet.
#define VOICE_NONE			UINT32_MAX

// A growable array of fixed-size items, doubled when full.
static int
grow(void **items, size_t *cap, size_t count, size_t size)
{
	if (count < *cap) {
		return 0;
	}
	size_t want = *cap ? *cap * 2 : 64;
	void *p = realloc(*items, want * size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	*items = p;
	*cap = want;
	return 0;
}

// The time in samples of a tick, through the tempo map: rounded to the nearest sample, from exact integers.
static uint32_t
tick_time(const Segment *map, size_t segments, uint32_t ppq, uint32_t tick)
{
	size_t s = 0;
	while (s + 1 < segments && map[s + 1].tick <= tick) {
		s++;
	}
	const uint64_t elapsed = map[s].elapsed + (uint64_t)(tick - map[s].tick) * map[s].tempo;
	const uint64_t den = (uint64_t)ppq * MICROSECONDS;
	return (uint32_t)((elapsed * SCSP_RATE + den / 2) / den);
}

// The points of a zone a slot goes through in an output sample, for its key, bent by bend cents.
static double
pitch_step(const Sf2Zone *z, double bend)
{
	const double cents = (double)z->scale_tuning * (z->key - z->root_key) + z->tune + bend;
	return pow(2.0, cents / CENTS_OCTAVE) * z->rate / SCSP_RATE;
}

// The slot's $10 word for a step of that many points: 2^OCT * (1024 + FNS) / 1024 of them, at 44,100 Hz (ST-077-R2
// p. 73).
uint16_t
song_pitch_word(double ratio, uint32_t *clamped)
{
	int oct = (int)floor(log2(ratio));
	int fns = (int)rint((ratio / ldexp(1.0, oct) - 1.0) * FNS_ONE);
	if (fns >= FNS_ONE) {
		oct++;
		fns -= FNS_ONE;
	}
	if (oct < OCT_MIN) {
		oct = OCT_MIN;
		fns = 0;
		(*clamped)++;
	} else if (oct > OCT_MAX) {
		oct = OCT_MAX;
		fns = FNS_MAX;
		(*clamped)++;
	}
	return (uint16_t)(((unsigned)oct & OCT_FIELD_MASK) << OCT_SHIFT | (unsigned)fns);
}

// The steps of 3 dB a side goes down for a place x (0 the centre, 1 all the way to the other side).
static int
pan_steps(double x)
{
	if (x >= 1.0) {
		return DIPAN_STEPS_MAX;
	}
	int steps = (int)rint(-20.0 * log10(1.0 - x) / DIPAN_STEP_DB);
	return steps > DIPAN_STEPS_MAX ? DIPAN_STEPS_MAX : steps;
}

// TL and DIPAN for a gain on each side: TL the louder's, DIPAN what the other is under it (#707).
uint16_t
song_level_word(double left, double right)
{
	const double most = left > right ? left : right;
	const double least = left > right ? right : left;
	int tl = TL_MAX, dipan = 0;

	if (most > 0.0) {
		tl = (int)rint(-TL_STEPS_PER_HALVING * log2(most));
		tl = tl < 0 ? 0 : (tl > TL_MAX ? TL_MAX : tl);
		dipan = pan_steps(1.0 - least / most);
		if (dipan != 0 && left > right) {
			dipan |= DIPAN_LEFT;
		}
	}
	return (uint16_t)((unsigned)tl << SCSP_SONG_TL_SHIFT | (unsigned)dipan);
}

// TL and DIPAN for a zone at a note-on, by the song format's rule (docs/decisions.md).
static uint16_t
level_word(const Sf2Zone *z, int volume, int expression, int pan)
{
	const double v = (double)z->velocity / MIDI_MAX;
	const double vol = (double)volume / MIDI_MAX;
	const double expr = (double)expression / MIDI_MAX;
	const double gain = v * v * vol * vol * expr * expr * pow(10.0, -z->attenuation / CENTIBELS_PER_DECADE);
	int tl = TL_MAX;
	if (gain > 0.0) {
		tl = (int)rint(-TL_STEPS_PER_HALVING * log2(gain));
		tl = tl < 0 ? 0 : (tl > TL_MAX ? TL_MAX : tl);
	}
	double p = z->pan / SF2_PAN_RANGE + (double)(pan - PAN_CENTRE) / (PAN_CENTRE);
	p = p < -1.0 ? -1.0 : (p > 1.0 ? 1.0 : p);
	int dipan = 0;
	if (p > 0.0) {
		dipan = pan_steps(p);
	} else if (p < 0.0 && pan_steps(-p) > 0) {
		dipan = DIPAN_LEFT | pan_steps(-p);
	}
	return (uint16_t)((unsigned)tl << SCSP_SONG_TL_SHIFT | (unsigned)dipan);
}

// A SoundFont time, in timecents, as samples at the SCSP's rate: 2^(timecents / 1200) seconds (the SoundFont 2.01
// specification, 8.1.3).
static double
timecents_samples(int timecents)
{
	return SCSP_RATE * pow(2.0, timecents / CENTS_OCTAVE);
}

// The samples one step of the attenuation takes at rate r (1 to 1FH), as the console runs it.
static double
eg_step_samples(unsigned r)
{
	if (r > EG_RATE_FASTEST_FALL) {
		r = EG_RATE_FASTEST_FALL;
	}
	if (r & 1) {
		return EG_ODD_RATE * ldexp(1.0, EG_SLOWEST_SHIFT - (int)(r - 1) / 2);
	}
	return ldexp(1.0, EG_SLOWEST_SHIFT - (int)r / 2);
}

// The rate, 1 to 1FH, whose length is nearest `samples` by ratio: the attack's measured length, or a whole fall's.
static unsigned
eg_rate(double samples, int attack)
{
	unsigned best = EG_RATE_FASTEST;
	double best_distance = HUGE_VAL;
	for (unsigned r = 1; r <= EG_RATE_FASTEST; r++) {
		const double length = attack ? (double)eg_attack_samples[r] : EG_STEPS * eg_step_samples(r);
		const double distance = fabs(log(length / samples));
		if (distance < best_distance) {
			best_distance = distance;
			best = r;
		}
	}
	return best;
}

// A zone's $08 and $0A words: its attack, decay and release as the nearest rates, its sustain as DL (#202).
static void
eg_words(const Sf2Zone *z, uint16_t *eg_attack, uint16_t *eg_release)
{
	const unsigned ar = eg_rate(timecents_samples(z->attack_tc), 1);
	const unsigned d1r = eg_rate(timecents_samples(z->decay_tc), 0);
	const unsigned rr = eg_rate(timecents_samples(z->release_tc), 0);
	long dl = lround(z->sustain_cb / EG_DL_CENTIBELS);
	dl = dl < 0 ? 0 : (dl > EG_DL_MAX ? EG_DL_MAX : dl);
	*eg_attack = (uint16_t)(d1r << EG_D1R_SHIFT | ar);
	*eg_release = (uint16_t)(EG_KRS_OFF << EG_KRS_SHIFT | (unsigned)dl << EG_DL_SHIFT | rr);
}

// The song's zone of an Sf2Zone, found among those already made or added; -1 after printing why when the zone can't
// be played by a slot.
static long
zone_index(const char *mid_path, const Sf2 *sf2, const Sf2Zone *z, Song *song, size_t *cap)
{
	SongZone n;
	const int loop = (z->sample_modes == 1 || z->sample_modes == 3) && z->loop_end > z->loop_start;
	n.start = z->start;
	n.points = NULL;
	n.skip = 0;
	n.sample = z->sample;
	if (loop) {
		n.count = z->loop_end - z->start + 1;
		n.loop_copy = z->loop_start;
	} else {
		n.count = z->end - z->start;
		n.loop_copy = SONG_NO_LOOP_COPY;
	}
	if (z->end < z->start || n.count == 0 || z->start + n.count > sf2->points || (loop && z->loop_start < z->start)) {
		fprintf(stderr, "satasset: %s: sample %s: its points %u..%u are past the .sf2's\n", mid_path,
			sf2->samples[z->sample].name, (unsigned)z->start, (unsigned)(z->start + n.count));
		return -1;
	}
	if (n.count > SLOT_POINTS_MAX) {
		fprintf(stderr, "satasset: %s: sample %s: %u points; a slot reaches 65,536 (LSA and LEA are 16-bit, "
			"ST-077-R2 p. 37)\n", mid_path, sf2->samples[z->sample].name, (unsigned)n.count);
		return -1;
	}
	n.lsa = (uint16_t)(loop ? z->loop_start - z->start : 0);
	n.lea = (uint16_t)(loop ? z->loop_end - z->start : n.count - 1);
	n.control = loop ? CONTROL_LOOP : 0;
	eg_words(z, &n.eg_attack, &n.eg_release);
	for (size_t i = 0; i < song->zone_count; i++) {
		const SongZone *o = &song->zones[i];
		if (o->start == n.start && o->count == n.count && o->loop_copy == n.loop_copy && o->lsa == n.lsa &&
		    o->lea == n.lea && o->control == n.control && o->eg_attack == n.eg_attack &&
		    o->eg_release == n.eg_release) {
			return (long)i;
		}
	}
	if (grow((void **)&song->zones, cap, song->zone_count, sizeof(SongZone)) != 0) {
		return -1;
	}
	song->zones[song->zone_count] = n;
	return (long)song->zone_count++;
}

static int
edge_compare(const void *a, const void *b)
{
	const Edge *x = a, *y = b;
	if (x->time != y->time) {
		return x->time < y->time ? -1 : 1;
	}
	if (x->kind != y->kind) {
		return x->kind < y->kind ? -1 : 1;
	}
	return x->index < y->index ? -1 : (x->index > y->index ? 1 : 0);
}

// A channel's bend in cents (#203, the song format's rule): (bend - 8192) / 8192 of its range, so 0 is the range
// down and 16383 a step of the 8192 short of it up.
static double
bend_cents(int bend, int semitones, int cents)
{
	return (double)(bend - BEND_CENTRE) * (semitones * CENTS_SEMITONE + cents) / BEND_CENTRE;
}

// The channel's change at time t (#203): every entry of it still sounding, its release included (#208), gets the pitch
// (op SCSP_SONG_OP_PITCH, with bend cents) or the level (SCSP_SONG_OP_LEVEL, with volume, expression and pan) the
// channel gives it now, as a change when that differs from the entry's own. Returns 1 when out of memory.
static int
changes_add(Entry *entries, size_t entry_n, uint8_t channel, uint32_t t, uint8_t op, double bend, int volume,
	int expression, int pan, Change **changes, size_t *change_n, size_t *change_cap)
{
	uint32_t clamped = 0;	// counted at the key on: a bend past OCT's range plays at its end too
	for (size_t i = 0; i < entry_n; i++) {
		Entry *en = &entries[i];
		if (en->channel != channel || (en->ended && (double)t >= en->off + en->release)) {
			continue;
		}
		const double step = (op == SCSP_SONG_OP_PITCH) ? pitch_step(&en->src, bend) : 0.0;
		const uint16_t now = (op == SCSP_SONG_OP_PITCH) ? song_pitch_word(step, &clamped)
			: level_word(&en->src, volume, expression, pan);
		uint16_t *mine = (op == SCSP_SONG_OP_PITCH) ? &en->pitch_now : &en->level_now;
		if (now == *mine) {
			continue;
		}
		if (grow((void **)changes, change_cap, *change_n, sizeof(Change)) != 0) {
			return 1;
		}
		(*changes)[*change_n].time = t;
		(*changes)[*change_n].entry = (uint32_t)i;
		(*changes)[*change_n].op = op;
		(*changes)[*change_n].value = now;
		(*changes)[*change_n].step = step;
		(*change_n)++;
		*mine = now;
	}
	return 0;
}

int
song_build(const char *mid_path, const Smf *smf, const Sf2 *sf2, Song *song)
{
	memset(song, 0, sizeof(*song));
	if (smf->tracks > SCSP_SONG_TRACKS_MAX) {
		fprintf(stderr, "satasset: %s: %u tracks; a song holds 32 (a bit each in the tracks' mask)\n", mid_path,
			(unsigned)smf->tracks);
		return 1;
	}
	song->tracks = smf->tracks;

	int failed = 1;
	Segment *map = NULL;
	Entry *entries = NULL;
	Note *notes = NULL;
	Edge *edges = NULL;
	Change *changes = NULL;
	uint32_t *entry_voice = NULL;
	size_t map_n = 0, map_cap = 0, entry_n = 0, entry_cap = 0, note_n = 0, note_cap = 0, zone_cap = 0;
	size_t change_n = 0, change_cap = 0;

	// The tempo map: a segment from each tempo event, with the tick-microseconds before it.
	if (grow((void **)&map, &map_cap, 0, sizeof(Segment)) != 0) {
		goto out;
	}
	map[0].tick = 0;
	map[0].elapsed = 0;
	map[0].tempo = SMF_TEMPO_DEFAULT;
	map_n = 1;
	for (size_t i = 0; i < smf->count; i++) {
		const SmfEvent *e = &smf->events[i];
		if (e->kind != SMF_TEMPO) {
			continue;
		}
		Segment *last = &map[map_n - 1];
		if (e->tick == last->tick) {
			last->tempo = e->value;
			continue;
		}
		const uint64_t elapsed = last->elapsed + (uint64_t)(e->tick - last->tick) * last->tempo;
		if (grow((void **)&map, &map_cap, map_n, sizeof(Segment)) != 0) {
			goto out;
		}
		map[map_n].tick = e->tick;
		map[map_n].elapsed = elapsed;
		map[map_n].tempo = e->value;
		map_n++;
	}

	int bank[MIDI_CHANNELS], program[MIDI_CHANNELS], volume[MIDI_CHANNELS], expression[MIDI_CHANNELS],
		pan[MIDI_CHANNELS], bend[MIDI_CHANNELS], bend_semitones[MIDI_CHANNELS], bend_cents_[MIDI_CHANNELS],
		rpn[MIDI_CHANNELS], sustain[MIDI_CHANNELS];
	for (int c = 0; c < MIDI_CHANNELS; c++) {
		bank[c] = 0;
		program[c] = 0;
		volume[c] = VOLUME_DEFAULT;
		expression[c] = EXPRESSION_DEFAULT;
		pan[c] = PAN_CENTRE;
		bend[c] = BEND_CENTRE;
		bend_semitones[c] = BEND_SEMITONES_DEFAULT;
		bend_cents_[c] = 0;
		rpn[c] = RPN_NONE;
		sustain[c] = 0;
	}

	for (size_t i = 0; i < smf->count; i++) {
		const SmfEvent *e = &smf->events[i];
		const uint32_t t = tick_time(map, map_n, smf->ppq, e->tick);
		const uint8_t c = e->channel;
		switch (e->kind) {
		case SMF_PITCH_BEND:
			bend[c] = (int)e->value;
			if (changes_add(entries, entry_n, c, t, SCSP_SONG_OP_PITCH, bend_cents(bend[c], bend_semitones[c],
			    bend_cents_[c]), 0, 0, 0, &changes, &change_n, &change_cap) != 0) {
				goto out;
			}
			break;
		case SMF_OTHER_CHANNEL:
			song->pressures++;
			break;
		case SMF_PROGRAM:
			program[c] = e->data1;
			break;
		case SMF_CONTROL: {
			int level = 0, pitch = 0;
			if (e->data1 == CC_BANK_SELECT) {
				bank[c] = e->data2;
			} else if (e->data1 == CC_VOLUME) {
				volume[c] = e->data2;
				level = 1;
			} else if (e->data1 == CC_EXPRESSION) {
				expression[c] = e->data2;
				level = 1;
			} else if (e->data1 == CC_PAN) {
				pan[c] = e->data2;
				level = 1;
			} else if (e->data1 == CC_RPN_MSB) {
				rpn[c] = (rpn[c] & ((1 << RPN_BITS) - 1)) | e->data2 << RPN_BITS;
			} else if (e->data1 == CC_RPN_LSB) {
				rpn[c] = (rpn[c] & ~((1 << RPN_BITS) - 1)) | e->data2;
			} else if (e->data1 == CC_DATA_ENTRY_MSB || e->data1 == CC_DATA_ENTRY_LSB) {
				// Data entry sets the selected parameter: only RPN 0 is carried; another goes uncounted
				// with its selection, which is counted below.
				if (rpn[c] == RPN_PITCH_BEND_RANGE) {
					if (e->data1 == CC_DATA_ENTRY_MSB) {
						bend_semitones[c] = e->data2;
					} else {
						bend_cents_[c] = e->data2;
					}
					pitch = 1;
				} else {
					song->controllers++;
				}
			} else if (e->data1 == CC_SUSTAIN) {
				const int down = e->data2 >= SUSTAIN_DOWN;
				if (sustain[c] && !down) {
					// The pedal's release ends the notes it held.
					for (size_t k = 0; k < note_n; k++) {
						if (notes[k].held && notes[k].channel == c) {
							notes[k].held = 0;
							for (size_t en = 0; en < entry_n; en++) {
								if (entries[en].note == k) {
									entries[en].off = t;
									entries[en].ended = 1;
								}
							}
						}
					}
				}
				sustain[c] = down;
			} else {
				song->controllers++;
			}
			if ((level && changes_add(entries, entry_n, c, t, SCSP_SONG_OP_LEVEL, 0.0, volume[c], expression[c],
			    pan[c], &changes, &change_n, &change_cap) != 0) || (pitch && changes_add(entries, entry_n, c, t,
			    SCSP_SONG_OP_PITCH, bend_cents(bend[c], bend_semitones[c], bend_cents_[c]), 0, 0, 0, &changes,
			    &change_n, &change_cap) != 0)) {
				goto out;
			}
			break;
		}
		case SMF_END_OF_TRACK:
			if (t > song->length) {
				song->length = t;
			}
			break;
		case SMF_NOTE_ON: {
			const int b = (e->channel == MIDI_PERCUSSION_CHANNEL) ? SF2_PERCUSSION_BANK : bank[e->channel];
			Sf2Zone zones[ZONES_MAX];
			const int n = sf2_zones(sf2, b, program[e->channel], e->data1, e->data2, zones, ZONES_MAX);
			// A note that plays nothing is still a note: its note-off is its own, not another's of its key.
			if (grow((void **)&notes, &note_cap, note_n, sizeof(Note)) != 0) {
				goto out;
			}
			notes[note_n].track = e->track;
			notes[note_n].channel = e->channel;
			notes[note_n].key = e->data1;
			notes[note_n].sounding = 1;
			notes[note_n].held = 0;
			if (n <= 0) {
				song->unplayed++;
				if (n < 0) {
					song->no_preset++;
				}
			}
			for (int z = 0; z < n && z < ZONES_MAX; z++) {
				const long zi = zone_index(mid_path, sf2, &zones[z], song, &zone_cap);
				if (zi < 0) {
					goto out;
				}
				song->ignored_generators |= zones[z].ignored;
				if (grow((void **)&entries, &entry_cap, entry_n, sizeof(Entry)) != 0) {
					goto out;
				}
				Entry *en = &entries[entry_n++];
				en->on = t;
				en->off = 0;
				en->ended = 0;
				en->stolen = 0;
				// The release ends at the latest a whole fall at RR after the key off: from the loudest, as a key
				// off past the sustain at DL 0 finds it. //? A key off in the attack, the decay or above DL 0 finds
				// the attenuation higher, and the release ends sooner: the changes after that write a silent slot,
				// which costs events and nothing else. The attack's levels from 19H up aren't known (decisions.md).
				en->release = EG_STEPS * eg_step_samples(song->zones[zi].eg_release & EG_RR_MASK);
				en->track = e->track;
				en->channel = c;
				en->zone = (uint16_t)zi;
				en->note = (uint32_t)note_n;
				en->src = zones[z];
				en->step = pitch_step(&zones[z], bend_cents(bend[c], bend_semitones[c], bend_cents_[c]));
				en->pitch = song_pitch_word(en->step, &song->pitch_clamped);
				en->level = level_word(&zones[z], volume[c], expression[c], pan[c]);
				en->pitch_now = en->pitch;
				en->level_now = en->level;
			}
			note_n++;
			break;
		}
		case SMF_NOTE_OFF:
			// The earliest started note of the same track, channel and key still down ends, or with the sustain
			// pedal down goes on until the pedal's release (#203).
			for (size_t k = 0; k < note_n; k++) {
				Note *nt = &notes[k];
				if (nt->sounding && nt->track == e->track && nt->channel == c && nt->key == e->data1) {
					nt->sounding = 0;
					if (sustain[c]) {
						nt->held = 1;
						break;
					}
					for (size_t en = 0; en < entry_n; en++) {
						if (entries[en].note == k) {
							entries[en].off = t;
							entries[en].ended = 1;
						}
					}
					break;
				}
			}
			break;
		default:
			break;
		}
	}
	for (size_t en = 0; en < entry_n; en++) {
		if (!entries[en].ended) {
			entries[en].off = song->length;
		}
		if (entries[en].off > song->length) {
			song->length = entries[en].off;
		}
	}

	// Every entry's key on and key off and every change, in time order: at the same time the offs, then the ons, then
	// the changes, each kind as the entries and changes came.
	const size_t edge_n = entry_n * 2 + change_n;
	edges = malloc((edge_n ? edge_n : 1) * sizeof(Edge));
	song->events = malloc((edge_n ? edge_n : 1) * sizeof(SongEvent));
	if (!edges || !song->events) {
		fprintf(stderr, "satasset: out of memory\n");
		goto out;
	}
	for (size_t en = 0; en < entry_n; en++) {
		edges[2 * en].time = entries[en].on;
		edges[2 * en].kind = EDGE_ON;
		edges[2 * en].index = (uint32_t)en;
		edges[2 * en + 1].time = entries[en].off;
		edges[2 * en + 1].kind = EDGE_OFF;
		edges[2 * en + 1].index = (uint32_t)en;
	}
	for (size_t ch = 0; ch < change_n; ch++) {
		edges[entry_n * 2 + ch].time = changes[ch].time;
		edges[entry_n * 2 + ch].kind = EDGE_CHANGE;
		edges[entry_n * 2 + ch].index = (uint32_t)ch;
	}
	qsort(edges, edge_n, sizeof(Edge), edge_compare);

	// The voices: a key on takes the free voice released longest ago, a new voice when none is free, and past
	// SCSP_SONG_VOICES_MAX the voice whose key on came first (its note's key off is then dropped). A voice released
	// is free, its release still sounding or not: the release goes on until another key on takes the voice.
	long holder[SCSP_SONG_VOICES_MAX];	// the entry a voice holds keyed on, or -1
	long sounder[SCSP_SONG_VOICES_MAX];	// the entry a voice sounds, its release included (#208): the last keyed on
	uint32_t keyed[SCSP_SONG_VOICES_MAX], released[SCSP_SONG_VOICES_MAX];
	entry_voice = malloc((entry_n ? entry_n : 1) * sizeof(uint32_t));
	if (!entry_voice) {
		fprintf(stderr, "satasset: out of memory\n");
		goto out;
	}
	for (size_t en = 0; en < entry_n; en++) {
		entry_voice[en] = VOICE_NONE;
	}
	uint32_t used = 0, sounding = 0, order = 0;
	for (size_t i = 0; i < edge_n; i++) {
		const Edge *ed = &edges[i];
		SongEvent *ev = &song->events[song->event_count];
		if (ed->kind == EDGE_CHANGE) {
			// A change reaches the voice only while it still sounds the change's entry, its release included
			// (changes_add ends that at the release's end, #208): not once another note took the voice (#203).
			const Change *chg = &changes[ed->index];
			const uint32_t v = entry_voice[chg->entry];
			if (v == VOICE_NONE || sounder[v] != (long)chg->entry) {
				continue;
			}
			ev->time = ed->time;
			ev->op = chg->op;
			ev->voice = (uint8_t)v;
			ev->track = entries[chg->entry].track;
			ev->zone = 0;
			ev->pitch = (chg->op == SCSP_SONG_OP_PITCH) ? chg->value : 0;
			ev->step = chg->step;
			ev->level = (chg->op == SCSP_SONG_OP_LEVEL) ? chg->value : 0;
			song->event_count++;
			song->changes++;
			continue;
		}
		Entry *en = &entries[ed->index];
		if (ed->kind == EDGE_OFF) {
			if (en->stolen) {
				continue;
			}
			const uint32_t v = entry_voice[ed->index];
			holder[v] = -1;
			released[v] = order++;
			sounding--;
			ev->time = ed->time;
			ev->op = SCSP_SONG_OP_KEY_OFF;
			ev->voice = (uint8_t)v;
			ev->track = en->track;
			ev->zone = 0;
			ev->pitch = 0;
			ev->step = 0.0;
			ev->level = 0;
			song->event_count++;
			continue;
		}
		sounding++;
		if (sounding > song->voices_needed) {
			song->voices_needed = (uint16_t)sounding;
			song->voices_needed_at = ed->time;
		}
		long pick = -1;
		for (uint32_t v = 0; v < used; v++) {
			if (holder[v] < 0 && (pick < 0 || released[v] < released[pick])) {
				pick = (long)v;
			}
		}
		if (pick < 0 && used < SCSP_SONG_VOICES_MAX) {
			pick = (long)used++;
		}
		if (pick < 0) {
			for (uint32_t v = 0; v < used; v++) {
				if (pick < 0 || keyed[v] < keyed[pick]) {
					pick = (long)v;
				}
			}
			entries[holder[pick]].stolen = 1;
			song->stolen++;
			sounding--;
		}
		holder[pick] = (long)ed->index;
		sounder[pick] = (long)ed->index;
		keyed[pick] = order++;
		entry_voice[ed->index] = (uint32_t)pick;
		ev->time = ed->time;
		ev->op = SCSP_SONG_OP_KEY_ON;
		ev->voice = (uint8_t)pick;
		ev->track = en->track;
		ev->zone = en->zone;
		ev->pitch = en->pitch;
		ev->step = en->step;
		ev->level = en->level;
		song->event_count++;
	}
	song->voices = (uint16_t)used;
	failed = 0;

out:
	free(map);
	free(entries);
	free(notes);
	free(edges);
	free(changes);
	free(entry_voice);
	if (failed) {
		song_free(song);
	}
	return failed;
}

uint32_t
song_point_bytes(const SongZone *zone)
{
	return (zone->control & SONG_CONTROL_PCM8B) ? 1 : 2;
}

size_t
song_points_owner(const Song *song, size_t i)
{
	const SongZone *z = &song->zones[i];
	for (size_t j = 0; j < i; j++) {
		const SongZone *w = &song->zones[j];
		if (w->start == z->start && w->count == z->count && w->loop_copy == z->loop_copy && w->points == z->points) {
			return j;
		}
	}
	return i;
}

uint32_t
song_points_bytes(const Song *song)
{
	uint32_t bytes = 0;
	for (size_t i = 0; i < song->zone_count; i++) {
		if (song_points_owner(song, i) == i) {
			bytes += song->zones[i].count * song_point_bytes(&song->zones[i]);
		}
	}
	return bytes;
}

// What song_lower keeps of each zone.
typedef struct {
	size_t owner;		// song_points_owner's, before anything is lowered
	double slowest;		// the least step of its owner's notes, their bends among them
	double part;		// its new rate, as a part of the one it had
} ZoneRate;

// Zone i's points, and those of the zones that share them, at the rate the options give; its line on stdout. *clipped
// gains the points held at full scale. Returns 0, or 1 with the reason on stderr.
static int
zone_lower(const char *mid_path, const RateOptions *options, const Sf2 *sf2, Song *song, size_t i, ZoneRate *rates,
	unsigned long *clipped)
{
	const SongZone old = song->zones[i];
	const int loops = (old.loop_copy != SONG_NO_LOOP_COPY);
	const Sf2Sample *from = &sf2->samples[old.sample];
	RateSample sample;
	RateResult result;
	char text[RATE_TEXT_MAX];
	float *values = malloc((size_t)old.count * sizeof(float));

	if (!values) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	for (uint32_t k = 0; k < old.count; k++) {
		values[k] = sf2->data[old.start + k] / POINT_SCALE;
	}
	sample.samples = values;
	// The zone's last point with a loop is the loop's first again, which rate_lower puts itself.
	sample.count = loops ? old.count - 1 : old.count;
	sample.loop = loops ? old.lsa + old.skip : RATE_NO_LOOP;
	sample.rate = from->rate;
	// No bound: OCT goes up to 7, so a slot plays any rate a .sf2 has.
	sample.ceiling = UINT32_MAX;
	sample.slowest = ldexp(1.0, OCT_MIN) / rates[i].slowest;
	if (rate_lower(mid_path, options, &sample, &result) != 0) {
		free(values);
		return 1;
	}
	rate_describe(options, &sample, &result, text);
	free(values);

	const Audio audio = { 1, 1, result.count, result.samples };
	unsigned long held = 0;
	int16_t *points = audio_to_pcm16(&audio, &held);
	free(result.samples);
	if (!points) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	*clipped += held;
	for (size_t j = i; j < song->zone_count; j++) {
		SongZone *z = &song->zones[j];
		if (rates[j].owner != i) {
			continue;
		}
		z->points = points;
		z->count = result.count;
		rates[j].part = (double)result.up / result.down;
		// Where a sample offset starts it, at the new rate: the point nearest, the loop's first at the latest.
		const uint32_t last = loops ? result.loop : result.count - 1;
		z->skip = (uint32_t)lrint(z->skip * rates[j].part);
		z->skip = z->skip > last ? last : z->skip;
		z->lsa = (uint16_t)(loops ? result.loop - z->skip : 0);
		z->lea = (uint16_t)(result.count - 1 - z->skip);
	}
	printf("satasset: %s: %s: %s, %lu bytes (from %lu)\n", mid_path, from->name, text,
		(unsigned long)result.count * song_point_bytes(&old), (unsigned long)old.count * song_point_bytes(&old));
	return 0;
}

int
song_lower(const char *mid_path, const RateOptions *options, const Sf2 *sf2, Song *song)
{
	ZoneRate *rates = malloc((song->zone_count ? song->zone_count : 1) * sizeof(ZoneRate));
	uint16_t sounding[SCSP_SONG_VOICES_MAX] = { 0 };	// the zone each voice was last keyed on with
	unsigned long clipped = 0;

	if (!rates) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}
	for (size_t i = 0; i < song->zone_count; i++) {
		rates[i].owner = song_points_owner(song, i);
		rates[i].slowest = HUGE_VAL;
		rates[i].part = 1.0;
	}
	for (size_t e = 0; e < song->event_count; e++) {
		const SongEvent *ev = &song->events[e];
		if (ev->op == SCSP_SONG_OP_KEY_ON) {
			sounding[ev->voice] = ev->zone;
		} else if (ev->op != SCSP_SONG_OP_PITCH) {
			continue;
		}
		ZoneRate *owner = &rates[rates[sounding[ev->voice]].owner];
		if (ev->step < owner->slowest) {
			owner->slowest = ev->step;
		}
	}
	for (size_t i = 0; i < song->zone_count; i++) {
		if (rates[i].owner == i && zone_lower(mid_path, options, sf2, song, i, rates, &clipped) != 0) {
			free(rates);
			return 1;
		}
	}
	// The pitches: a point is up / down of an old one, so a slot goes through that many fewer. Worked out from the step
	// again, not from the word, which is already rounded: at a half the word is the same, an octave down.
	song->pitch_clamped = 0;
	for (size_t e = 0; e < song->event_count; e++) {
		SongEvent *ev = &song->events[e];
		uint32_t bends = 0;	// a bend past OCT's range isn't counted, as changes_add doesn't
		if (ev->op == SCSP_SONG_OP_KEY_ON) {
			sounding[ev->voice] = ev->zone;
		} else if (ev->op != SCSP_SONG_OP_PITCH) {
			continue;
		}
		ev->step *= rates[sounding[ev->voice]].part;
		ev->pitch = song_pitch_word(ev->step, (ev->op == SCSP_SONG_OP_KEY_ON) ? &song->pitch_clamped : &bends);
	}
	free(rates);
	if (clipped != 0) {
		fprintf(stderr, "satasset: %s: warning: %lu points past full scale were held at it\n", mid_path, clipped);
	}
	return 0;
}

void
song_free(Song *song)
{
	// A block of lowered points is one for every zone that shares it, the first of them its owner.
	for (size_t i = song->zone_count; i-- > 0;) {
		if (song->zones[i].points != NULL && song_points_owner(song, i) == i) {
			free(song->zones[i].points);
		}
	}
	free(song->zones);
	free(song->events);
	memset(song, 0, sizeof(*song));
}
