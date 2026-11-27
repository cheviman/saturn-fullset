/**
 *    Name:         sf2.h
 *    Description:  A SoundFont 2 file read, and the zones a note plays found in it (#107), for satasset's song
 *                  format (song.c).
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SF2_H
#define SATASSET_SF2_H

#include <stddef.h>
#include <stdint.h>

// The generators the song format reads (the SoundFont 2.01 specification, section 8.1.2). Any other a zone sets is a
// bit of Sf2Zone.ignored, so the tool can say what it doesn't carry.
#define SF2_GEN_START_OFFSET		0
#define SF2_GEN_END_OFFSET		1
#define SF2_GEN_STARTLOOP_OFFSET	2
#define SF2_GEN_ENDLOOP_OFFSET		3
#define SF2_GEN_START_COARSE_OFFSET	4
#define SF2_GEN_END_COARSE_OFFSET	12
#define SF2_GEN_PAN			17
#define SF2_GEN_INSTRUMENT		41
#define SF2_GEN_KEY_RANGE		43
#define SF2_GEN_VEL_RANGE		44
#define SF2_GEN_STARTLOOP_COARSE_OFFSET	45
#define SF2_GEN_KEYNUM			46
#define SF2_GEN_VELOCITY		47
#define SF2_GEN_INITIAL_ATTENUATION	48
#define SF2_GEN_ENDLOOP_COARSE_OFFSET	50
#define SF2_GEN_COARSE_TUNE		51
#define SF2_GEN_FINE_TUNE		52
#define SF2_GEN_SAMPLE_ID		53
#define SF2_GEN_SAMPLE_MODES		54
#define SF2_GEN_SCALE_TUNING		56
#define SF2_GEN_OVERRIDING_ROOT_KEY	58
#define SF2_GEN_COUNT			61	// endOper: the first number past the last generator
// The most generators a zone holds: one of each at most (the specification has a zone set a generator once), with
// room to spare; a file with a zone of more is refused, as no right zone has them.
#define SF2_ZONE_GENS_MAX		64

// A sample's header (shdr), its points absolute in the smpl chunk.
typedef struct {
	char name[21];
	uint32_t start, end;		// end: the first point after the sample
	uint32_t loop_start, loop_end;	// loop_end: the first point after the loop
	uint32_t rate;			// Hz
	uint8_t original_pitch;		// the MIDI key it was recorded at
	int8_t correction;		// cents
	uint16_t link, type;
} Sf2Sample;

// A zone as a note plays it: the preset's and the instrument's zones put together as the specification has it (an
// instrument zone's generators over the instrument's global zone's, the preset zone's added to those it may add to).
typedef struct {
	uint32_t sample;		// the shdr index
	uint32_t start, end;		// absolute points in smpl, with the address offsets added
	uint32_t loop_start, loop_end;	// the same
	int sample_modes;		// 0 no loop, 1 loop, 3 loop while the key is down then the rest; 2 is read as 0
	int root_key;			// overridingRootKey when 0 to 127, else the sample's original pitch (60 for 128 to
					// 254 and for 255, as the specification says to take an unknown pitch)
	int key;			// the key the pitch is worked out from: the keynum generator when 0 to 127, else the
					// note's
	int tune;			// cents: coarseTune * 100 + fineTune + the sample's correction
	int scale_tuning;		// cents a key, 100 by default
	int attenuation;		// centibels, initialAttenuation (0 to 1440), preset's added
	int pan;			// -500 (left) to 500 (right), in 0.1 %, preset's added, then clamped
	int velocity;			// the velocity generator when 0 to 127, else the note's
	uint32_t rate;			// the sample's rate
	int attack_tc;			// attackVolEnv, timecents, preset's added (#202)
	int decay_tc;			// decayVolEnv, timecents, preset's added: the time of a whole (100 %) fall
	int sustain_cb;			// sustainVolEnv, centibels below the peak, preset's added
	int release_tc;			// releaseVolEnv, timecents, preset's added: the time of a whole fall
	uint64_t ignored;		// bit n: the preset's or the instrument's zones (global ones included) set
					// generator n, which the song format doesn't carry
} Sf2Zone;

typedef struct {
	const int16_t *data;		// smpl's points, little-endian in the file, read into host order
	uint32_t points;
	Sf2Sample *samples;
	uint32_t sample_count;		// without the terminal EOS record
	// The pdta chunks as read, for sf2_zones.
	const uint8_t *phdr, *pbag, *pgen, *inst, *ibag, *igen;
	uint32_t preset_count, instrument_count;	// without the terminal records
	uint32_t pbag_count, pgen_count, ibag_count, igen_count;	// with them
	int16_t *points_owned;		// what data points into
} Sf2;

// Reads the file's bytes into sf2. Returns 0, or 1 after printing "satasset: <path>: <why>" on stderr: not a RIFF
// sfbk, no smpl, a pdta chunk missing or whose size is not a whole number of its records, an index past its table
// (a bag past the generators, an instrument or a sample past theirs, a sample's points past smpl). A 24-bit file's
// sm24 chunk is read past: the song format plays the 16 bits of smpl.
int sf2_read(const char *path, const uint8_t *buf, size_t size, Sf2 *sf2);

// The zones a note plays: of the preset with this bank and program, each preset zone whose key and velocity ranges
// hold key and velocity, and in its instrument each zone whose ranges hold them too (a range missing is 0 to 127; a
// global zone is no zone of its own). Writes up to max zones, returns how many there are (possibly more than max),
// or -1 when no preset has this bank and program.
int sf2_zones(const Sf2 *sf2, int bank, int program, int key, int velocity, Sf2Zone *zones, int max);

void sf2_free(Sf2 *sf2);

#endif
