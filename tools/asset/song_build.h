/**
 *    Name:         song_build.h
 *    Description:  satasset's song format, its conversion (#107): a .mid read by smf.c and its .sf2 read by sf2.c
 *                  into the key ons and key offs the 68000's driver plays, each note's zone, pitch, level and place
 *                  worked out, and each a voice (song_build.c). song.c lays the result out as the song image
 *                  (scsp/song.h).
 *    Version:      0.4.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (what module_song.c shares: 8-bit zones that start inside a sample, the level and pitch
 *                  words, a single play's end, #707); 22-12-2026 (song_lower: the zones' points at a lower rate, #974)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SONG_BUILD_H
#define SATASSET_SONG_BUILD_H

#include <stddef.h>
#include <stdint.h>

#include "rate.h"
#include "smf.h"
#include "sf2.h"

// No loop copy: the zone plays its points as they are.
#define SONG_NO_LOOP_COPY	UINT32_MAX

// A zone as a slot plays it: its points from the .sf2, and the slot's words for them. Two notes that play the same
// points the same way share one.
typedef struct {
	uint32_t start;		// the first point, in sf2->data
	uint32_t count;		// points: the zone's data is sf2->data[start .. start + count), or points when it has them
	uint32_t skip;		// the zone plays them from this one on: its SA is there, and LSA and LEA count from it (a
				// module's sample offset, #707; 0 for a .mid's)
	int16_t *points;	// the zone's points at a lower rate (song_lower), the loop's copy among them, one block for
				// every zone that had the same ones; NULL for the .sf2's
	uint32_t sample;	// the .sf2's sample they are from
	uint32_t loop_copy;	// with the loop, the index in sf2->data of the loop start: the zone's last point is
				// that one, so the data at LEA is the data at LSA (ST-077-R2 p. 38); else
				// SONG_NO_LOOP_COPY
	uint16_t lsa, lea;	// the slot's LSA and LEA, in points from the zone's first
	uint16_t control;	// the slot's $00 bits the zone sets: LPCTL (bits 6-5) and PCM8B (bit 4: a module's 8-bit
				// sample, #707; 0: the .sf2's points are 16-bit)
	uint16_t eg_attack;	// the slot's $08 word: D1R and AR from the .sf2's decay and attack (#202)
	uint16_t eg_release;	// the slot's $0A word: KRS off, DL from the sustain, RR from the release
} SongZone;

// A key on or off, or a change of a sounding voice's pitch or level (#203), in time order.
typedef struct {
	uint32_t time;		// samples at 44,100 Hz from the song's start, at the tempo as written
	uint8_t op;		// SCSP_SONG_OP_KEY_ON, KEY_OFF, PITCH, LEVEL or LOOP
	uint8_t voice;		// 0 to SCSP_SONG_VOICES_MAX - 1
	uint16_t track;		// the .mid's track
	uint16_t zone;		// KEY_ON: the index in Song.zones
	uint16_t pitch;		// KEY_ON and PITCH: the slot's $10 word, OCT and FNS
	double step;		// KEY_ON and PITCH: what that word rounds, the zone's points an output sample
	uint16_t level;		// KEY_ON and LEVEL: TL << SCSP_SONG_TL_SHIFT | DIPAN
} SongEvent;

typedef struct {
	SongZone *zones;
	size_t zone_count;
	SongEvent *events;
	size_t event_count;
	uint32_t length;		// the song's end: the .mid's last end of track, in samples
	uint32_t once;			// a module's: where a play without the loop ends, when that is before its end; or 0
	uint16_t tracks;		// the .mid's tracks
	uint16_t voices;		// the most voices the events use at once, at most SCSP_SONG_VOICES_MAX
	uint16_t voices_needed;		// the most (note, zone) pairs sounding at once: more than SCSP_SONG_VOICES_MAX
					// means some key ons took a sounding voice
	uint32_t voices_needed_at;	// when (samples) the most were first sounding
	uint32_t stolen;		// key ons that took a sounding voice
	uint32_t unplayed;		// note-ons that play no zone
	uint32_t no_preset;		// of those, the ones whose bank and program have no preset
	uint32_t pitch_clamped;		// (note, zone) pairs whose rate is past OCT's range, played at its end
	uint64_t ignored_generators;	// bit n: a zone a note plays sets generator n, which the format doesn't carry
	uint32_t changes;		// PITCH and LEVEL events: pitch bends, fades and pans on sounding notes (#203)
	uint32_t controllers;		// control events other than bank select (0), data entry (6, 38), volume (7),
					// pan (10), expression (11), the sustain pedal (64) and RPN select (100, 101),
					// not carried
	uint32_t pressures;		// polyphonic and channel pressure events, not carried
} Song;

// Builds song from the .mid and the .sf2. Returns 0, or 1 after printing "satasset: <mid_path>: <why>" on stderr:
// more tracks than SCSP_SONG_TRACKS_MAX, or a zone longer than a slot reaches (65,536 points: LSA and LEA are 16-bit,
// ST-077-R2 p. 37).
int song_build(const char *mid_path, const Smf *smf, const Sf2 *sf2, Song *song);

// Lowers the points the song's zones play as the options say (rate.h, #974), each zone's pitches with them, so every note
// sounds at the pitch it had; a zone stays as it was when that is no smaller, or when its lowest note would go under the
// slowest a slot steps. A line for each on stdout: the sample, its rate out and in, what it lost and its bytes. Returns
// 0, or 1 with the reason on stderr.
int song_lower(const char *mid_path, const RateOptions *options, const Sf2 *sf2, Song *song);

// The slot's words, for module_song.c too (#707): $10 for a step of that many points an output sample, *clamped gaining
// one when it is past OCT's range; and TL << SCSP_SONG_TL_SHIFT | DIPAN for a gain on each side, 1.0 all of it.
uint16_t song_pitch_word(double step, uint32_t *clamped);
uint16_t song_level_word(double left, double right);

// The slot's $00 bits a zone sets.
#define SONG_CONTROL_LOOP	(1 << 5)	// LPCTL's normal loop (ST-077-R2 p. 38, Table 4.14)
#define SONG_CONTROL_PCM8B	(1 << 4)	// 8-bit points (ST-077-R2 p. 37, Table 4.13)
// The $08 and $0A words of an envelope that is only the key on and the key off: AR and RR their fastest (1FH), D1R, D2R
// and DL 0, KRS off (ST-077-R2 p. 40-43).
#define SONG_EG_ATTACK_FASTEST	0x001F
#define SONG_EG_RELEASE_FASTEST	0x3C1F
// A slot reaches LEA, a 16-bit count of samples from SA (ST-077-R2 p. 37).
#define SONG_SLOT_POINTS_MAX	0x10000

// The bytes a zone's point takes in sound RAM: 1 or 2.
uint32_t song_point_bytes(const SongZone *zone);

// The zone whose points zone i shares: the first with the same ones, i itself when none before it has them.
size_t song_points_owner(const Song *song, size_t i);

// The bytes of sound RAM the song's points take, each shared block once.
uint32_t song_points_bytes(const Song *song);

void song_free(Song *song);

#endif
