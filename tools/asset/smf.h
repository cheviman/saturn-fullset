/**
 *    Name:         smf.h
 *    Description:  A Standard MIDI File read into one list of events in time order (#107), for satasset's song
 *                  format (song.c).
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SMF_H
#define SATASSET_SMF_H

#include <stddef.h>
#include <stdint.h>

// What an event is. A note-on with velocity 0 is read as SMF_NOTE_OFF, as the SMF 1.0 specification has it.
typedef enum {
	SMF_NOTE_OFF,		// data1 the key, data2 the release velocity (0 for a note-on with velocity 0)
	SMF_NOTE_ON,		// data1 the key, data2 the velocity, 1 to 127
	SMF_CONTROL,		// data1 the controller, data2 its value
	SMF_PROGRAM,		// data1 the program
	SMF_PITCH_BEND,		// value the 14-bit bend, 0 to 16383 (8192 the centre)
	SMF_OTHER_CHANNEL,	// polyphonic and channel pressure: status and data as read
	SMF_TEMPO,		// value the microseconds per quarter note (meta event FF 51)
	SMF_END_OF_TRACK	// meta event FF 2F: the track's end
} SmfKind;

typedef struct {
	uint32_t tick;		// absolute, in the file's ticks
	uint16_t track;		// the MTrk chunk's index, from 0
	uint8_t kind;		// SmfKind
	uint8_t channel;	// 0 to 15, for the channel events
	uint8_t data1;
	uint8_t data2;
	uint32_t value;		// SMF_TEMPO and SMF_PITCH_BEND
} SmfEvent;

typedef struct {
	uint16_t format;	// 0 or 1
	uint16_t tracks;
	uint16_t ppq;		// ticks per quarter note
	SmfEvent *events;	// every track's events merged, sorted by tick, then by track, then in the track's order
	size_t count;
	uint32_t skipped_sysex;	// system exclusive events read past
	uint32_t skipped_meta;	// meta events other than tempo and end of track read past
} Smf;

// Reads the file's bytes into smf. Returns 0, or 1 after printing "satasset: <path>: <why>" on stderr: not an SMF,
// a format other than 0 and 1, an SMPTE division (the division's high bit set), a chunk or an event cut short, a data
// byte where a status is needed with no running status, a track without its end of track.
int smf_read(const char *path, const uint8_t *buf, size_t size, Smf *smf);

void smf_free(Smf *smf);

#endif
