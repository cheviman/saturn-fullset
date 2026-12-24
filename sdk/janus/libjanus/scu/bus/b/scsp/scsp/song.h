/**
 *    Name:         song.h
 *    Description:  The song image (#107): what satasset's song format writes from a .mid and its .sf2 or from a
 *                  tracker's module (#707), what
 *                  scsp_sound_song_load() copies into sound RAM, and what Janus's 68000 sound driver plays. Read by
 *                  three compilers (satasset on the host, libjanus on the SH-2, the driver on the 68000), so it holds
 *                  only numbers: no types, no libc.
 *    Version:      0.4.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (format 4: LOOP and ONCE, #707); 27-11-2026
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
 *
 *    A tracker's module (#707) comes the same way: satasset plays it, and its rows, ticks and effects are these events.
 *    Its tracks are the module's channels, and its zones may have 8-bit points and start inside a sample another zone
 *    plays whole. A song that goes back to a place after its start says it with LOOP, and one that isn't the same the
 *    second time round holds what differs, with ONCE where the first ends.
 */

#ifndef _JANUS_SCSP_SONG_H_
#define _JANUS_SCSP_SONG_H_

/// @file
/// @brief The song image format (#107): header, zone table, event stream and op codes that satasset
/// writes
/// from a .mid and its .sf2 and the SCSP sound driver plays from sound RAM.
/// @details Every offset is in bytes from the image's first byte and every field a 16-bit big-endian
/// word, or a long
/// where noted; the 68000 reads the image in sound RAM as it is.

/// @brief The song image's magic word at SCSP_SONG_H_MAGIC: 0x534F, the ASCII "SO".
#define SCSP_SONG_MAGIC			0x534F	/* "SO" */
/// @brief The song image's format version; 3 adds pitch and level changes during a note's release
/// (#208), 4 the LOOP and ONCE events (#707).
#define SCSP_SONG_FORMAT		0x0004	/* 2: PITCH and LEVEL (#203); 3: they reach a note's release (#208);
						 * 4: LOOP and ONCE (#707) */

/* The header. */
/// @brief Byte offset of the magic word in the song image header; holds SCSP_SONG_MAGIC ("SO").
#define SCSP_SONG_H_MAGIC		0x00	/* SCSP_SONG_MAGIC */
/// @brief Byte offset of the format version in the song image header; holds SCSP_SONG_FORMAT.
#define SCSP_SONG_H_FORMAT		0x02	/* SCSP_SONG_FORMAT */
/// @brief Byte offset of the voice count in the header; 1 to SCSP_SONG_VOICES_MAX slots keyed on at
/// once.
#define SCSP_SONG_H_VOICES		0x04	/* the most slots the song keys on at once, 1 to SCSP_SONG_VOICES_MAX */
/// @brief Byte offset of the track count in the header; 1 to SCSP_SONG_TRACKS_MAX MIDI tracks.
#define SCSP_SONG_H_TRACKS		0x06	/* the .mid's tracks, 1 to SCSP_SONG_TRACKS_MAX */
/// @brief Byte offset of a long holding the zone table's byte offset in the image.
#define SCSP_SONG_H_ZONES		0x08	/* long: the zone table's offset */
/// @brief Byte offset of a long holding the first event's byte offset in the image.
#define SCSP_SONG_H_EVENTS		0x0C	/* long: the first event's offset */
/// @brief Byte offset of a long holding the image's total size in bytes, samples included.
#define SCSP_SONG_H_SIZE		0x10	/* long: the image's size in bytes, its samples included */
/// @brief Byte offset of a long holding the song's length in samples at 44,100 Hz,
/// at the written tempo, the time of its END event, or of its ONCE.
#define SCSP_SONG_H_LENGTH		0x14	/* long: the song's length in samples at 44,100 Hz, at the tempo as
						 * written: the time of its END event, or of its ONCE */
/// @brief The song image header size in bytes: 0x18.
#define SCSP_SONG_HEADER_SIZE		0x18

/// @brief Maximum simultaneous voice slots the SCSP can key on: 32.
#define SCSP_SONG_VOICES_MAX		32	/* the SCSP's slots (ST-077-R2 p. 25) */
/// @brief Maximum MIDI tracks a song can carry: 32, one bit each in the tracks' mask.
#define SCSP_SONG_TRACKS_MAX		32	/* a bit each in the tracks' mask */

/* A zone: one of the bank's samples as a slot plays it. The table has one per sample, loop, envelope and start the song
 * uses; a sample two zones share is in the image once, and a zone may start inside it (#707). */
/// @brief Byte offset within a zone of a long giving the sample's byte offset in the image,
/// even for a 16-bit one.
#define SCSP_SONG_Z_SA			0x00	/* long: the sample's offset in the image, even for a 16-bit sample, whose
						 * SA is (ST-077-R2 p. 37) */
/// @brief Byte offset within a zone of the slot's $00 word: LPCTL and PCM8B,
/// without KYONEX, KYONB and SA[19:16].
#define SCSP_SONG_Z_CONTROL		0x04	/* the slot's $00 word without KYONEX, KYONB and SA[19:16]: LPCTL and
						 * PCM8B (p. 35-38) */
/// @brief Offset within a zone of the slot's LSA: the loop start, in samples from SA.
#define SCSP_SONG_Z_LSA			0x06	/* the slot's LSA: the loop start, in samples from SA (p. 37) */
/// @brief Offset within a zone of the slot's LEA: the loop end, or the sample end.
#define SCSP_SONG_Z_LEA			0x08	/* the slot's LEA: the loop end, or the end (p. 37) */
/// @brief Offset within a zone of the slot's $08 word: D2R, D1R, EGHOLD and AR.
#define SCSP_SONG_Z_EG_ATTACK		0x0A	/* the slot's $08 word: D2R, D1R, EGHOLD, AR (p. 40) */
/// @brief Offset within a zone of the slot's $0A word: LPSLNK, KRS, DL and RR.
#define SCSP_SONG_Z_EG_RELEASE		0x0C	/* the slot's $0A word: LPSLNK, KRS, DL, RR (p. 41) */
/// @brief The zone entry size in bytes: 0x10, with the word at 0x0E always zero.
#define SCSP_SONG_ZONE_SIZE		0x10	/* the word at 0x0E is 0 */

/* The events, one after the other from SCSP_SONG_H_EVENTS, in time order. Each starts with its delta and its op
 * word; KEY_ON has three words more. The times are the .mid's, through its tempo map, in samples at 44,100 Hz
 * (the SCSP's rate, ST-077-R2 p. 10) at the tempo as written; the driver scales them by the play's tempo. */
/// @brief Offset within an event of the delta: samples after the previous event.
#define SCSP_SONG_E_DELTA		0x00	/* samples after the previous event (the first event: after the play) */
/// @brief Offset within an event of the op word: op in bits 15-12, track in bits 9-5, voice in bits
/// 4-0.
#define SCSP_SONG_E_OP			0x02	/* the op in bits 15-12, the track in bits 9-5, the voice in bits 4-0 */
/// @brief Offset within a KEY_ON event of the zone's index in the zone table.
#define SCSP_SONG_E_ZONE		0x04	/* KEY_ON: the zone's index in the table */
/// @brief Offset within a KEY_ON event of the slot's $10 word: OCT and FNS.
#define SCSP_SONG_E_PITCH		0x06	/* KEY_ON: the slot's $10 word, OCT and FNS (p. 73) */
/// @brief Offset within a KEY_ON event of TL in bits 15-8 and DIPAN in bits 4-0.
#define SCSP_SONG_E_LEVEL		0x08	/* KEY_ON: TL in bits 15-8 (p. 72), DIPAN in bits 4-0 (p. 86) */
/// @brief Byte offset within a PITCH or LEVEL event of the value: OCT/FNS or TL/DIPAN,
/// as KEY_ON.
#define SCSP_SONG_E_VALUE		0x04	/* PITCH: the slot's $10 word, as KEY_ON's; LEVEL: TL and DIPAN, as
						 * KEY_ON's */

/// @brief Right-shift to extract the op code from an event's op word: 12.
#define SCSP_SONG_OP_SHIFT		12
/// @brief Mask to extract the op code from an event's op word: 0x000F.
#define SCSP_SONG_OP_MASK		0x000F
/// @brief Right-shift to extract the track number from an event's op word: 5.
#define SCSP_SONG_TRACK_SHIFT		5
/// @brief Mask to extract the track number from an event's op word: 0x001F.
#define SCSP_SONG_TRACK_MASK		0x001F
/// @brief The voice field's mask (bits 4-0) in an event's op word.
#define SCSP_SONG_VOICE_MASK		0x001F
/// @brief The shift to extract TL from bits 15-8 of a KEY_ON or LEVEL event's value.
#define SCSP_SONG_TL_SHIFT		8
/// @brief The DIPAN field's mask (bits 4-0) in a KEY_ON or LEVEL event's value.
#define SCSP_SONG_DIPAN_MASK		0x001F

/// @brief Op 0x1: key the voice on with the zone, pitch and level given by the event.
#define SCSP_SONG_OP_KEY_ON		0x1	/* key the voice on with the zone, pitch and level: its slot keyed off
						 * first if it plays */
/// @brief Op 0x2: key the voice off, starting its envelope release.
#define SCSP_SONG_OP_KEY_OFF		0x2	/* key the voice off: its envelope releases */
/// @brief Op 0x3: advance by the delta only, marking a gap longer than a single delta.
#define SCSP_SONG_OP_WAIT		0x3	/* nothing but its delta: a gap longer than a delta holds */
/// @brief Op 0x4: the song's end; a looping play goes back to its LOOP or its first event, another
/// stops.
#define SCSP_SONG_OP_END		0x4	/* the song's end, the .mid's last end of track: a play with the loop
						 * goes on from its LOOP event, or from the first when it has none; a
						 * play without it stops */
/// @brief Op 0x5: change the voice's OCT/FNS pitch, if it still sounds that track's note.
#define SCSP_SONG_OP_PITCH		0x5	/* the voice's note is bent: its slot's $10 word (OCT, FNS) becomes
						 * the value, if the voice still sounds that track's note: keyed
						 * on, or in its release, until another KEY_ON takes it (#203,
						 * #208) */
/// @brief Op 0x6: change the voice's TL and DIPAN, if it still sounds that track's note.
#define SCSP_SONG_OP_LEVEL		0x6	/* the voice's note is faded or moved: its slot's TL and DIPAN become
						 * the value's, if the voice still sounds that track's note (#203,
						 * #208) */

/// @brief Op 0x7: where a play with the loop goes back to at END; without one, the first event.
#define SCSP_SONG_OP_LOOP		0x7	/* nothing but its delta, and the place a play with the loop goes back to
						 * at the END: the event after it (#707). Without one it is the first
						 * event */

/// @brief Op 0x8: where a play without the loop stops, in a song that isn't the same its second time round.
#define SCSP_SONG_OP_ONCE		0x8	/* nothing but its delta: a play without the loop stops here, as at the END,
						 * and one with it goes on (#707). A song that comes back to its start
						 * at another tempo or volume holds its second time round after it */

/// @brief The size in bytes of a KEY_ON event: delta, op, zone, pitch and level.
#define SCSP_SONG_KEY_ON_SIZE		0x0A
/// @brief The size in bytes of a KEY_OFF, WAIT, END, LOOP or ONCE event: delta and op only.
#define SCSP_SONG_EVENT_SIZE		0x04	/* KEY_OFF, WAIT, END, LOOP and ONCE */
/// @brief The size in bytes of a PITCH or LEVEL event: delta, op and value.
#define SCSP_SONG_CHANGE_SIZE		0x06	/* PITCH and LEVEL */
/// @brief The largest delta between events, 0xFFFF samples.
#define SCSP_SONG_DELTA_MAX		0xFFFF

/* The play's tempo: a factor on the song's times, 8.8 fixed point. SCSP_SONG_TEMPO_AS_WRITTEN plays the .mid's own
 * tempo map, twice that twice as fast. */
/// @brief Tempo factor 0x0100 (1.0 in 8.8 fixed point): plays the .mid's own tempo map.
#define SCSP_SONG_TEMPO_AS_WRITTEN	0x0100
/// @brief The shift to extract the integer part from the 8.8 fixed-point tempo factor.
#define SCSP_SONG_TEMPO_SHIFT		8

/* The driver's clock: the SCSP's timer A, counting every sample (TACTL 0, ST-077-R2 p. 92, Table 4.33), an 8-bit
 * up counter whose interrupt request is set each time it reaches FFH (p. 94), never reloaded, so the driver sees a
 * tick every 256 samples (Table 4.37's longest time at TACTL 0, 5.8050 ms). An event plays at the first tick at or
 * after its time, so up to a tick late. */
/// @brief Samples per driver tick: the SCSP timer A's 8-bit counter reaching FFH.
#define SCSP_SONG_TICK_SAMPLES		256

#endif /* !_JANUS_SCSP_SONG_H_ */
