/**
 *    Name:         song_build.c
 *    Description:  satasset's song format, its conversion (#107): a .mid and its .sf2 into the key ons and key offs
 *                  Janus's 68000 driver plays, each note's zones, pitch, level and place worked out and each (note,
 *                  zone) a voice. song.c lays the result out as the song image (scsp/song.h).
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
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
#define CONTROL_LOOP			(1 << 5)
// A slot reaches LEA, a 16-bit count of samples from SA (ST-077-R2 p. 37).
#define SLOT_POINTS_MAX			0x10000

typedef struct {
	uint32_t tick;
	uint64_t elapsed;	// sum of ticks * tempo before this segment, in tick-microseconds
	uint32_t tempo;
} Segment;

typedef struct {
	uint32_t on, off;	// samples
	uint16_t track;
	uint16_t zone;
	uint16_t pitch, level;
	uint32_t note;		// the note it belongs to
	int ended;
	int stolen;
} Entry;

typedef struct {
	uint16_t track;
	uint8_t channel, key;
	int sounding;
} Note;

typedef struct {
	uint32_t time;
	uint8_t off;		// 1 a key off, 0 a key on: offs first at the same time
	uint32_t entry;
} Edge;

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

// The slot's $10 word for a zone and a key: the rate is 2^OCT * (1024 + FNS) / 1024 of the sample's own at 44,100 Hz
// (ST-077-R2 p. 73).
static uint16_t
pitch_word(const Sf2Zone *z, uint32_t *clamped)
{
	const double cents = (double)z->scale_tuning * (z->key - z->root_key) + z->tune;
	const double ratio = pow(2.0, cents / CENTS_OCTAVE) * z->rate / SCSP_RATE;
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

// The song's zone of an Sf2Zone, found among those already made or added; -1 after printing why when the zone can't
// be played by a slot.
static long
zone_index(const char *mid_path, const Sf2 *sf2, const Sf2Zone *z, Song *song, size_t *cap)
{
	SongZone n;
	const int loop = (z->sample_modes == 1 || z->sample_modes == 3) && z->loop_end > z->loop_start;
	n.start = z->start;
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
	for (size_t i = 0; i < song->zone_count; i++) {
		const SongZone *o = &song->zones[i];
		if (o->start == n.start && o->count == n.count && o->loop_copy == n.loop_copy && o->lsa == n.lsa &&
		    o->lea == n.lea && o->control == n.control) {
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
	if (x->off != y->off) {
		return x->off ? -1 : 1;
	}
	return x->entry < y->entry ? -1 : (x->entry > y->entry ? 1 : 0);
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
	size_t map_n = 0, map_cap = 0, entry_n = 0, entry_cap = 0, note_n = 0, note_cap = 0, zone_cap = 0;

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
		pan[MIDI_CHANNELS];
	for (int c = 0; c < MIDI_CHANNELS; c++) {
		bank[c] = 0;
		program[c] = 0;
		volume[c] = VOLUME_DEFAULT;
		expression[c] = EXPRESSION_DEFAULT;
		pan[c] = PAN_CENTRE;
	}

	for (size_t i = 0; i < smf->count; i++) {
		const SmfEvent *e = &smf->events[i];
		const uint32_t t = tick_time(map, map_n, smf->ppq, e->tick);
		switch (e->kind) {
		case SMF_PITCH_BEND:
			song->pitch_bends++;
			break;
		case SMF_OTHER_CHANNEL:
			song->pressures++;
			break;
		case SMF_PROGRAM:
			program[e->channel] = e->data1;
			break;
		case SMF_CONTROL:
			if (e->data1 == CC_BANK_SELECT) {
				bank[e->channel] = e->data2;
			} else if (e->data1 == CC_VOLUME) {
				volume[e->channel] = e->data2;
			} else if (e->data1 == CC_EXPRESSION) {
				expression[e->channel] = e->data2;
			} else if (e->data1 == CC_PAN) {
				pan[e->channel] = e->data2;
			} else {
				song->controllers++;
			}
			break;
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
				en->track = e->track;
				en->zone = (uint16_t)zi;
				en->note = (uint32_t)note_n;
				en->pitch = pitch_word(&zones[z], &song->pitch_clamped);
				en->level = level_word(&zones[z], volume[e->channel], expression[e->channel], pan[e->channel]);
			}
			note_n++;
			break;
		}
		case SMF_NOTE_OFF:
			// The earliest started note of the same track, channel and key still sounding ends.
			for (size_t k = 0; k < note_n; k++) {
				Note *nt = &notes[k];
				if (nt->sounding && nt->track == e->track && nt->channel == e->channel && nt->key == e->data1) {
					nt->sounding = 0;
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

	// Every entry's key on and key off, in time order, offs first at the same time, then as the entries came.
	edges = malloc((entry_n ? entry_n : 1) * 2 * sizeof(Edge));
	song->events = malloc((entry_n ? entry_n : 1) * 2 * sizeof(SongEvent));
	if (!edges || !song->events) {
		fprintf(stderr, "satasset: out of memory\n");
		goto out;
	}
	for (size_t en = 0; en < entry_n; en++) {
		edges[2 * en].time = entries[en].on;
		edges[2 * en].off = 0;
		edges[2 * en].entry = (uint32_t)en;
		edges[2 * en + 1].time = entries[en].off;
		edges[2 * en + 1].off = 1;
		edges[2 * en + 1].entry = (uint32_t)en;
	}
	qsort(edges, entry_n * 2, sizeof(Edge), edge_compare);

	// The voices: a key on takes the free voice released longest ago, a new voice when none is free, and past
	// SCSP_SONG_VOICES_MAX the voice whose key on came first (its note's key off is then dropped).
	long holder[SCSP_SONG_VOICES_MAX];	// the entry a voice sounds, or -1
	uint32_t keyed[SCSP_SONG_VOICES_MAX], released[SCSP_SONG_VOICES_MAX];
	uint32_t *entry_voice = malloc((entry_n ? entry_n : 1) * sizeof(uint32_t));
	if (!entry_voice) {
		fprintf(stderr, "satasset: out of memory\n");
		goto out;
	}
	uint32_t used = 0, sounding = 0, order = 0;
	for (size_t i = 0; i < entry_n * 2; i++) {
		const Edge *ed = &edges[i];
		Entry *en = &entries[ed->entry];
		SongEvent *ev = &song->events[song->event_count];
		if (ed->off) {
			if (en->stolen) {
				continue;
			}
			const uint32_t v = entry_voice[ed->entry];
			holder[v] = -1;
			released[v] = order++;
			sounding--;
			ev->time = ed->time;
			ev->op = SCSP_SONG_OP_KEY_OFF;
			ev->voice = (uint8_t)v;
			ev->track = en->track;
			ev->zone = 0;
			ev->pitch = 0;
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
		holder[pick] = (long)ed->entry;
		keyed[pick] = order++;
		entry_voice[ed->entry] = (uint32_t)pick;
		ev->time = ed->time;
		ev->op = SCSP_SONG_OP_KEY_ON;
		ev->voice = (uint8_t)pick;
		ev->track = en->track;
		ev->zone = en->zone;
		ev->pitch = en->pitch;
		ev->level = en->level;
		song->event_count++;
	}
	song->voices = (uint16_t)used;
	free(entry_voice);
	failed = 0;

out:
	free(map);
	free(entries);
	free(notes);
	free(edges);
	if (failed) {
		song_free(song);
	}
	return failed;
}

void
song_free(Song *song)
{
	free(song->zones);
	free(song->events);
	memset(song, 0, sizeof(*song));
}
