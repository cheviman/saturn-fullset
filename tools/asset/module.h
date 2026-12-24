/**
 *    Name:         module.h
 *    Description:  satasset's reader of tracker modules (#707): a MOD, XM, S3M or IT file's samples, instruments,
 *                  orders and patterns in one shape, each format's effects under one set of names (module.c).
 *                  module_song.c plays them into the song's events.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MODULE_H
#define SATASSET_MODULE_H

#include <stddef.h>
#include <stdint.h>

#define MODULE_CHANNELS_MAX	64	// an IT pattern's channels, the most of the four formats
#define MODULE_NOTES		120	// C-0 to B-9; 60 plays a sample at its own rate
#define MODULE_NAME_MAX		32
#define MODULE_ENV_POINTS_MAX	25	// an IT envelope's; an XM's are 12
#define MODULE_PAN_NONE		(-1)	// the sample or the instrument sets no place
#define MODULE_PAN_FULL		256	// a place: 0 the left, 128 the centre, 256 the right

typedef enum { MODULE_MOD, MODULE_XM, MODULE_S3M, MODULE_IT } ModuleKind;

// A cell's note: 1 to MODULE_NOTES is a note, one more than its number.
#define NOTE_NONE		0
#define NOTE_FADE		253
#define NOTE_CUT		254
#define NOTE_OFF		255

// The four formats' effects under one set of names. The parameter is the file's own, but where a line says otherwise.
typedef enum {
	FX_NONE,
	FX_ARPEGGIO,		// MOD, XM 0; S3M, IT J
	FX_PORTA_UP,		// MOD, XM 1; S3M, IT F (its fine and extra fine ones in the parameter)
	FX_PORTA_DOWN,		// 2; E
	FX_TONE_PORTA,		// 3; G
	FX_VIBRATO,		// 4; H
	FX_TONE_PORTA_VOL,	// 5; L
	FX_VIBRATO_VOL,		// 6; K
	FX_TREMOLO,		// 7; R
	FX_PAN,			// 8, E8; X, S8: 0 to MODULE_PAN_FULL
	FX_OFFSET,		// 9; O
	FX_VOL_SLIDE,		// A; D
	FX_JUMP,		// B; B
	FX_VOLUME,		// C
	FX_BREAK,		// D; C: the row, the MOD's, the XM's and the S3M's decimal ones worked out
	FX_SPEED,		// F under 20h; A
	FX_TEMPO,		// F from 20h on; T
	FX_GLOBAL_VOLUME,	// XM G; V
	FX_GLOBAL_SLIDE,	// XM H; IT W
	FX_KEY_OFF,		// XM K
	FX_ENV_POSITION,	// XM L
	FX_PAN_SLIDE,		// XM P; IT P
	FX_RETRIG,		// XM R; Q
	FX_RETRIG_PLAIN,	// E9: the ticks alone
	FX_TREMOR,		// XM T; I
	FX_FINE_VIBRATO,	// U
	FX_CHANNEL_VOLUME,	// IT M
	FX_CHANNEL_SLIDE,	// IT N
	FX_PANBRELLO,		// IT Y
	FX_FINE_PORTA_UP,	// E1
	FX_FINE_PORTA_DOWN,	// E2
	FX_X_FINE_PORTA_UP,	// XM X1
	FX_X_FINE_PORTA_DOWN,	// XM X2
	FX_FINE_VOL_UP,		// EA
	FX_FINE_VOL_DOWN,	// EB
	FX_VIBRATO_WAVE,	// E4; S3
	FX_TREMOLO_WAVE,	// E7; S4
	FX_PANBRELLO_WAVE,	// IT S5
	FX_TICK_DELAY,		// IT S6
	FX_PATTERN_LOOP,	// E6; SB
	FX_NOTE_CUT,		// EC; SC
	FX_NOTE_DELAY,		// ED; SD
	FX_PATTERN_DELAY,	// EE; SE
	FX_NOTE_ACTION,		// IT S7: what happens to a channel's notes, and its envelopes on and off
	FX_HIGH_OFFSET,		// IT SA
	FX_MEMORY,		// S3M, IT S00: the last S command again
	FX_REFUSED		// an effect the song format doesn't carry: the build stops at it
} ModuleEffect;

// What the volume column does.
typedef enum {
	VOL_NONE,
	VOL_SET,		// 0 to 64
	VOL_SLIDE_UP,
	VOL_SLIDE_DOWN,
	VOL_FINE_UP,
	VOL_FINE_DOWN,
	VOL_VIBRATO_SPEED,	// XM: sets the speed, no vibrato of its own
	VOL_VIBRATO,		// the depth
	VOL_PAN,		// 0 to MODULE_PAN_FULL
	VOL_PAN_LEFT,
	VOL_PAN_RIGHT,
	VOL_TONE_PORTA,		// the slide's parameter, as FX_TONE_PORTA's
	VOL_PORTA_UP,		// the slide's parameter, as FX_PORTA_UP's
	VOL_PORTA_DOWN
} ModuleVolume;

typedef struct {
	uint8_t note;		// NOTE_NONE, 1 to MODULE_NOTES, NOTE_FADE, NOTE_CUT or NOTE_OFF
	uint8_t instrument;	// 0: none
	uint8_t volume;		// a ModuleVolume
	uint8_t effect;		// a ModuleEffect
	uint16_t volume_value;
	uint16_t param;
	uint8_t raw_effect;	// the file's own, for the messages: the MOD's and XM's digit or letter, the S3M's and IT's
				// letter, as a character
	uint8_t raw_param;
} ModuleCell;

typedef struct {
	uint16_t rows;
	ModuleCell *cells;	// rows * Module.channels, a row after the other
} ModulePattern;

typedef enum { LOOP_NONE, LOOP_FORWARD, LOOP_PINGPONG } ModuleLoop;

typedef struct {
	char name[MODULE_NAME_MAX];
	int16_t *points;	// an 8-bit sample's times 256
	uint32_t count;
	uint8_t bits;		// 8 or 16
	uint8_t loop;		// a ModuleLoop
	uint32_t loop_start, loop_end;	// loop_end: the first point after the loop
	uint8_t sustain_loop;	// IT: it has a loop until its key off, which a slot can't leave
	uint8_t stereo;
	uint8_t volume;		// 0 to 64
	uint8_t global_volume;	// 0 to 64
	int16_t pan;		// 0 to MODULE_PAN_FULL, or MODULE_PAN_NONE
	double rate;		// Hz at note 60: S3M, IT
	int8_t relative_note;	// XM: semitones
	int8_t finetune;	// MOD: eighths of a semitone; XM: 128ths
	// Its own vibrato: IT.
	uint8_t vibrato_type, vibrato_speed, vibrato_depth, vibrato_sweep;
} ModuleSample;

typedef struct {
	uint8_t on, loop, sustain, carry, filter;
	uint8_t count;
	uint8_t loop_start, loop_end;		// points
	uint8_t sustain_start, sustain_end;
	struct {
		uint16_t tick;
		int8_t value;			// 0 to 64; IT's pan and pitch: -32 to 32
	} points[MODULE_ENV_POINTS_MAX];
} ModuleEnvelope;

typedef enum { ENV_VOLUME, ENV_PAN, ENV_PITCH, ENV_COUNT } ModuleEnvelopeKind;

// IT's new note actions, and its duplicate checks and actions, by the file's numbers.
enum { NNA_CUT, NNA_CONTINUE, NNA_OFF, NNA_FADE };
enum { DCT_NONE, DCT_NOTE, DCT_SAMPLE, DCT_INSTRUMENT };
enum { DCA_CUT, DCA_OFF, DCA_FADE };

typedef struct {
	char name[MODULE_NAME_MAX];
	uint16_t sample[MODULE_NOTES];		// by the note played; 0: none
	uint8_t note[MODULE_NOTES];		// the note it plays its sample at
	ModuleEnvelope env[ENV_COUNT];
	uint32_t fadeout;			// a tick's fall, in 65536ths
	uint8_t nna, dct, dca;
	uint8_t global_volume;			// 0 to 128
	int16_t pan;				// 0 to MODULE_PAN_FULL, or MODULE_PAN_NONE
	int8_t pan_separation;			// IT: PPS, 8ths of a 64th of the width a semitone from pan_centre
	uint8_t pan_centre;
	uint8_t vibrato_type, vibrato_speed, vibrato_depth, vibrato_sweep;	// XM
	uint8_t filter;				// it sets a filter's cutoff or resonance
	uint8_t random;				// it varies its volume or its place at random
} ModuleInstrument;

typedef struct {
	ModuleKind kind;
	uint16_t channels;
	int16_t pan[MODULE_CHANNELS_MAX];	// 0 to MODULE_PAN_FULL
	uint8_t volume[MODULE_CHANNELS_MAX];	// 0 to 64
	uint8_t muted[MODULE_CHANNELS_MAX];
	uint8_t surround[MODULE_CHANNELS_MAX];	// IT: it starts in surround
	uint8_t speed;				// ticks a row
	uint8_t tempo;				// a tick is 2.5 / tempo seconds
	uint8_t global_volume;			// 0 to 128
	uint8_t linear;				// slides are parts of a semitone, not of a period
	uint8_t old_effects;			// IT: its flag
	uint8_t compatible_porta;		// IT: G has its own memory, and more
	uint8_t fast_slides;			// S3M: volume slides on the row's first tick too
	uint8_t has_instruments;		// a cell's instrument is one of instruments, not of samples
	uint16_t orders;
	uint16_t restart;			// the order it goes on from after the last
	uint16_t *order;			// ORDER_SKIP, ORDER_END, or a pattern
	uint16_t patterns;
	ModulePattern *pattern;
	uint16_t samples;
	ModuleSample *sample;			// the file's number less 1
	uint16_t instruments;
	ModuleInstrument *instrument;
} Module;

#define ORDER_SKIP		0xFFFE
#define ORDER_END		0xFFFF

// Whether the file's bytes are a module of one of the four formats, by its signature.
int module_is(const uint8_t *buf, size_t size);

// Reads the file's bytes into module. Returns 0, or 1 after printing "satasset: <path>: <why>" on stderr: a file cut
// short, a version of the format this doesn't read, or a sample packed in a way it doesn't.
int module_read(const char *path, const uint8_t *buf, size_t size, Module *module);

// The format's name, for a message.
const char *module_kind_name(ModuleKind kind);

void module_free(Module *module);

#endif
