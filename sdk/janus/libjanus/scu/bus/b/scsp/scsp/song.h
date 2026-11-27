/**
 *    Name:         song.h
 *    Description:  The song image (#107): what satasset's song format writes from a .mid and its .sf2, what
 *                  scsp_sound_song_load() copies into sound RAM, and what Janus's 68000 sound driver plays. Read by
 *                  three compilers (satasset on the host, libjanus on the SH-2, the driver on the 68000), so it holds
 *                  only numbers: no types, no libc.
 *    Version:      0.3.0
 *    Created:      25-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Every offset is in bytes from the image's first byte and every field a 16-bit big-endian word (a long where it
 *    says so, its high word first): the 68000 reads the image in sound RAM as it is, 16 bits at a time.
 *
 *    satasset resolves everything a note needs when it converts, so the driver only keys slots on and off at the
 *    times the events give: which of the .sf2's samples a note plays (its preset by the channel's bank and program,
 *    its zones by key and velocity), the slot's registers for it (LSA, LEA, LPCTL, the envelope), its pitch as
 *    OCT/FNS, its level as TL and its place as DIPAN, the times of the .mid's tempo map in samples, and which voice
 *    plays it. A voice is a slot: voice v is the play's first slot plus v. What the driver does at run time is what
 *    the game changes while the song plays: the tempo, and which tracks sound.
 *
 *    What changes a note while it sounds is worked out by satasset too (#203): a pitch bend becomes a PITCH event with
 *    the voice's new OCT/FNS, a volume, expression or pan change a LEVEL event with its new TL and DIPAN, for every
 *    voice that sounds a note of that channel then; the sustain pedal moves a note's KEY_OFF to the pedal's release.
 *    A note sounds until its release ends (#208): satasset takes the release to end a whole fall of the zone's RR
 *    after its KEY_OFF, and sends its changes until then, or until another note's KEY_ON takes its voice.
 */

#ifndef _JANUS_SCSP_SONG_H_
#define _JANUS_SCSP_SONG_H_

#define SCSP_SONG_MAGIC			0x534F	/* "SO" */
#define SCSP_SONG_FORMAT		0x0003	/* 2: PITCH and LEVEL (#203); 3: they reach a note's release (#208) */

/* The header. */
#define SCSP_SONG_H_MAGIC		0x00	/* SCSP_SONG_MAGIC */
#define SCSP_SONG_H_FORMAT		0x02	/* SCSP_SONG_FORMAT */
#define SCSP_SONG_H_VOICES		0x04	/* the most slots the song keys on at once, 1 to SCSP_SONG_VOICES_MAX */
#define SCSP_SONG_H_TRACKS		0x06	/* the .mid's tracks, 1 to SCSP_SONG_TRACKS_MAX */
#define SCSP_SONG_H_ZONES		0x08	/* long: the zone table's offset */
#define SCSP_SONG_H_EVENTS		0x0C	/* long: the first event's offset */
#define SCSP_SONG_H_SIZE		0x10	/* long: the image's size in bytes, its samples included */
#define SCSP_SONG_H_LENGTH		0x14	/* long: the song's length in samples at 44,100 Hz, at the tempo as
						 * written: the time of its END event */
#define SCSP_SONG_HEADER_SIZE		0x18

#define SCSP_SONG_VOICES_MAX		32	/* the SCSP's slots (ST-077-R2 p. 25) */
#define SCSP_SONG_TRACKS_MAX		32	/* a bit each in the tracks' mask */

/* A zone: one of the bank's samples as a slot plays it. The table has one per sample, loop and envelope the song
 * uses; a sample two zones share is in the image once. */
#define SCSP_SONG_Z_SA			0x00	/* long: the sample's offset in the image, even (a 16-bit sample's SA is,
						 * ST-077-R2 p. 37) */
#define SCSP_SONG_Z_CONTROL		0x04	/* the slot's $00 word without KYONEX, KYONB and SA[19:16]: LPCTL and
						 * PCM8B (p. 35-38) */
#define SCSP_SONG_Z_LSA			0x06	/* the slot's LSA: the loop start, in samples from SA (p. 37) */
#define SCSP_SONG_Z_LEA			0x08	/* the slot's LEA: the loop end, or the end (p. 37) */
#define SCSP_SONG_Z_EG_ATTACK		0x0A	/* the slot's $08 word: D2R, D1R, EGHOLD, AR (p. 40) */
#define SCSP_SONG_Z_EG_RELEASE		0x0C	/* the slot's $0A word: LPSLNK, KRS, DL, RR (p. 41) */
#define SCSP_SONG_ZONE_SIZE		0x10	/* the word at 0x0E is 0 */

/* The events, one after the other from SCSP_SONG_H_EVENTS, in time order. Each starts with its delta and its op
 * word; KEY_ON has three words more. The times are the .mid's, through its tempo map, in samples at 44,100 Hz
 * (the SCSP's rate, ST-077-R2 p. 10) at the tempo as written; the driver scales them by the play's tempo. */
#define SCSP_SONG_E_DELTA		0x00	/* samples after the previous event (the first event: after the play) */
#define SCSP_SONG_E_OP			0x02	/* the op in bits 15-12, the track in bits 9-5, the voice in bits 4-0 */
#define SCSP_SONG_E_ZONE		0x04	/* KEY_ON: the zone's index in the table */
#define SCSP_SONG_E_PITCH		0x06	/* KEY_ON: the slot's $10 word, OCT and FNS (p. 73) */
#define SCSP_SONG_E_LEVEL		0x08	/* KEY_ON: TL in bits 15-8 (p. 72), DIPAN in bits 4-0 (p. 86) */
#define SCSP_SONG_E_VALUE		0x04	/* PITCH: the slot's $10 word, as KEY_ON's; LEVEL: TL and DIPAN, as
						 * KEY_ON's */

#define SCSP_SONG_OP_SHIFT		12
#define SCSP_SONG_OP_MASK		0x000F
#define SCSP_SONG_TRACK_SHIFT		5
#define SCSP_SONG_TRACK_MASK		0x001F
#define SCSP_SONG_VOICE_MASK		0x001F
#define SCSP_SONG_TL_SHIFT		8
#define SCSP_SONG_DIPAN_MASK		0x001F

#define SCSP_SONG_OP_KEY_ON		0x1	/* key the voice on with the zone, pitch and level: its slot keyed off
						 * first if it plays */
#define SCSP_SONG_OP_KEY_OFF		0x2	/* key the voice off: its envelope releases */
#define SCSP_SONG_OP_WAIT		0x3	/* nothing but its delta: a gap longer than a delta holds */
#define SCSP_SONG_OP_END		0x4	/* the song's end, the .mid's last end of track: a play with the loop
						 * starts over from the first event, a play without it stops */
#define SCSP_SONG_OP_PITCH		0x5	/* the voice's note is bent: its slot's $10 word (OCT, FNS) becomes
						 * the value, if the voice still sounds that track's note: keyed
						 * on, or in its release, until another KEY_ON takes it (#203,
						 * #208) */
#define SCSP_SONG_OP_LEVEL		0x6	/* the voice's note is faded or moved: its slot's TL and DIPAN become
						 * the value's, if the voice still sounds that track's note (#203,
						 * #208) */

#define SCSP_SONG_KEY_ON_SIZE		0x0A
#define SCSP_SONG_EVENT_SIZE		0x04	/* KEY_OFF, WAIT and END */
#define SCSP_SONG_CHANGE_SIZE		0x06	/* PITCH and LEVEL */
#define SCSP_SONG_DELTA_MAX		0xFFFF

/* The play's tempo: a factor on the song's times, 8.8 fixed point. SCSP_SONG_TEMPO_AS_WRITTEN plays the .mid's own
 * tempo map, twice that twice as fast. */
#define SCSP_SONG_TEMPO_AS_WRITTEN	0x0100
#define SCSP_SONG_TEMPO_SHIFT		8

/* The driver's clock: the SCSP's timer A, counting every sample (TACTL 0, ST-077-R2 p. 92, Table 4.33), an 8-bit
 * up counter whose interrupt request is set each time it reaches FFH (p. 94), never reloaded, so the driver sees a
 * tick every 256 samples (Table 4.37's longest time at TACTL 0, 5.8050 ms). An event plays at the first tick at or
 * after its time, so up to a tick late. */
#define SCSP_SONG_TICK_SAMPLES		256

#endif /* !_JANUS_SCSP_SONG_H_ */
