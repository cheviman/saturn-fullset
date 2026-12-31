/**
 *    Name:         sound.h
 *    Description:  The mailbox between the SH-2's sound API (scsp_sound_*, scsp.h) and Janus's 68000 sound
 *                  driver (sdk/sound): where it is in sound RAM, its words, and the commands it carries.
 *                  Read by both compilers, so it holds only numbers: no types, no libc.
 *    Version:      0.10.0
 *    Created:      23-11-2026
 *    Modified:     31-12-2026 (0.10.0: FEED_OPEN's PCM8B, feeds of 8-bit samples, #1265);
 *                  30-12-2026 (0.9.0: a feed's blocks shorter than CA's, #1221); 26-12-2026 (0.8.0: HOLD, HOLD_STREAM and START, #1064); 25-12-2026 (0.7.0: SEND, #1019); 24-12-2026 (0.6.0: CHANGE, #999); 02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Every offset is in bytes and every field is a 16-bit word (a long where it says so), big endian as both
 *    CPUs read it: the 68000's bus to sound RAM is 16 bits wide, and the SH-2 reaches it through the B-bus with
 *    16-bit writes (sdk/tests/m68k copies its program that way). Offsets, not a struct, so the two compilers
 *    can't lay the mailbox out differently.
 *
 *    One writer per word: the SH-2 writes the entries and HEAD, the 68000 writes READY, TAIL, DONE and
 *    REFUSED. The SH-2 fills the entry at HEAD and only then moves HEAD on; the driver executes the entry at
 *    TAIL, counts it in DONE (or REFUSED), and only then moves TAIL on. The queue is full when HEAD + 1 is
 *    TAIL (one entry stays empty, so full and empty differ).
 */

#ifndef _JANUS_SCSP_SOUND_H_
#define _JANUS_SCSP_SOUND_H_

/// @file
/// @brief The mailbox between the SH-2's sound API and the 68000 sound driver: its layout in sound RAM,
/// the queue parameters, and the command and entry field definitions both CPUs share.

/* Sound RAM as both CPUs address it from the 68000's side: 512 KB from address 0 (the 68000's map,
 * emu/src/m68k/m68k.cpp, and sdk/cmake/m68k-sound-ram.ld), with the SCSP's MEM4MB at 1 (ST-077-R2 p. 5). */
/// @brief Sound RAM size: 512 KB, the space the 68000 driver and samples occupy.
#define SCSP_SOUND_RAM_SIZE		0x080000

/* The mailbox: right after the 68000's vector table (256 longwords, 1 KB), in the driver's image, so the
 * copy that loads the driver also clears it. The driver's vectors.sx puts it there and stops the build if
 * it lands anywhere else. */
/// @brief Byte offset of the mailbox in sound RAM, right after the 68000's vector table (1 KB).
#define SCSP_SOUND_MAILBOX		0x000400

/* The mailbox's words, from SCSP_SOUND_MAILBOX. */
/// @brief Mailbox offset of the 32-bit big-endian driver-end pointer in the image.
#define SCSP_SOUND_MB_DRIVER_END	0x00	/* long, in the image: the first byte past the driver (its code,
						 * data, stack and .bss); samples go from there up */
/// @brief Byte offset of the driver's version word in the mailbox; holds SCSP_SOUND_VERSION.
#define SCSP_SOUND_MB_VERSION		0x04	/* in the image: SCSP_SOUND_VERSION */
/// @brief Byte offset of the ready word in the mailbox; the 68000 writes SCSP_SOUND_READY.
#define SCSP_SOUND_MB_READY		0x06	/* 68000: SCSP_SOUND_READY once its start-up is done, 0 before */
/// @brief Byte offset of the head index in the mailbox; written by the SH-2 to queue commands.
#define SCSP_SOUND_MB_HEAD		0x08	/* SH-2: the entry it fills next */
/// @brief Byte offset of the tail index in the mailbox; written by the 68000 as it executes commands.
#define SCSP_SOUND_MB_TAIL		0x0A	/* 68000: the entry it executes next */
/// @brief Byte offset of the done counter in the mailbox; the 68000 increments it per command.
#define SCSP_SOUND_MB_DONE		0x0C	/* 68000: commands executed, modulo 65536: the acknowledgement */
/// @brief Mailbox offset of the refused counter; the 68000 increments it per rejected
/// command.
#define SCSP_SOUND_MB_REFUSED		0x0E	/* 68000: commands it took off the queue and refused (an unknown
						 * opcode or slot), modulo 65536 */
/// @brief Byte offset of the first command entry in the mailbox's queue area.
#define SCSP_SOUND_MB_QUEUE		0x10	/* the first entry */

/// @brief Number of command entries in the queue; one stays empty, so 15 commands can wait.
#define SCSP_SOUND_QUEUE_LENGTH		16	/* entries; one stays empty, so 15 commands can wait */
/// @brief Size of one command entry in bytes (16 words at 2 bytes each).
#define SCSP_SOUND_ENTRY_SIZE		0x20	/* 16 words an entry */
/// @brief Total byte size of the mailbox: the header words plus all queue entries.
#define SCSP_SOUND_MAILBOX_SIZE		(SCSP_SOUND_MB_QUEUE + SCSP_SOUND_QUEUE_LENGTH * SCSP_SOUND_ENTRY_SIZE)

/// @brief Sound driver protocol version (currently 4) agreed by the SH-2 and 68000.
#define SCSP_SOUND_VERSION		0x0004	/* 2: EFFECT (#108); 3: STREAM (#175); 4: the SONG_* commands (#107). The
						 * FEED_* ones (#17), CHANGE (#999) and HOLD (#1064) are still 4: satasset makes songs
						 * only for its own number, and they change nothing that a song uses */
/// @brief The value 0x5244 ("RD") the 68000 driver writes to the ready word when start-up is done.
#define SCSP_SOUND_READY		0x5244	/* "RD" */

/* An entry's words, from the entry's first byte. A command uses the ones it names; the driver reads no
 * other. */
/// @brief Byte offset of the operation code word in a command entry (SCSP_SOUND_OP_*).
#define SCSP_SOUND_E_OP			0x00	/* SCSP_SOUND_OP_* */
/// @brief Byte offset of the slot number word in a command entry (0 to 31).
#define SCSP_SOUND_E_SLOT		0x02	/* 0 to 31 */
/// @brief Byte offset of the flags word in a command entry (SCSP_SOUND_F_* for PLAY).
#define SCSP_SOUND_E_FLAGS		0x04	/* PLAY: SCSP_SOUND_F_*; FEED_OPEN: PCM8B alone (#1265) */
/// @brief Byte offset of the sample address high word (bits 19-16) in a command entry.
#define SCSP_SOUND_E_SA_HI		0x06	/* PLAY, STREAM: the sample's byte address in sound RAM, bits 19-16 */
/// @brief Byte offset of the sample address low word (bits 15-0) in a command entry.
#define SCSP_SOUND_E_SA_LO		0x08	/* PLAY, STREAM: bits 15-0 */
/// @brief Byte offset of the loop start word in a command entry (samples from SA for PLAY).
#define SCSP_SOUND_E_LSA		0x0A	/* PLAY: the loop start, in samples from SA; STREAM: its bits 15-0 */
/// @brief Byte offset of the loop end word in a command entry (samples from SA for PLAY).
#define SCSP_SOUND_E_LEA		0x0C	/* PLAY: the loop end (or the end), in samples from SA */
/// @brief Byte offset of the octave word in a command entry (-8 to 7, two's complement).
#define SCSP_SOUND_E_OCT		0x0E	/* PLAY: the octave, -8 to 7, as a 16-bit two's complement */
/// @brief Byte offset of the frequency number word in a command entry (0 to 1023).
#define SCSP_SOUND_E_FNS		0x10	/* PLAY: the frequency number, 0 to 1023 */
/// @brief Entry offset of the level word: TL 0-255 for PLAY/LEVEL, EFSDL 0-7 for EFFECT, IMXL 0-7 for SEND.
#define SCSP_SOUND_E_LEVEL		0x12	/* PLAY, LEVEL: the slot's TL, 0 (loudest) to 255; EFFECT: its
						 * EFSDL, 0 (nothing) to 7; SEND: its IMXL, the same */
/// @brief Entry offset of the pan word: DIPAN or EFPAN, 0 to 31; ISEL, 0 to 15, for SEND.
#define SCSP_SOUND_E_PAN		0x14	/* PLAY, LEVEL: the slot's DIPAN, 0 to 31; EFFECT: its EFPAN, 0 to
						 * 31; SEND: its ISEL, 0 to 15 */
/// @brief Byte offset of the sample length high word (bits 31-16) in a STREAM entry.
#define SCSP_SOUND_E_LENGTH_HI		0x16	/* STREAM: the sample's length in samples, bits 31-16 */
/// @brief Byte offset of the sample length low word (bits 15-0) in a STREAM entry.
#define SCSP_SOUND_E_LENGTH_LO		0x18	/* STREAM: bits 15-0 */
/// @brief Byte offset of the loop start high word (bits 31-16) in a STREAM entry.
#define SCSP_SOUND_E_LOOP_HI		0x1A	/* STREAM: the loop start's bits 31-16 (bits 15-0 in LSA) */
/// @brief Byte offset of the ring address high word (bits 19-16) in a STREAM entry.
#define SCSP_SOUND_E_RING_HI		0x1C	/* STREAM: the ring's byte address in sound RAM, bits 19-16 */
/// @brief Entry word at 0x1E: STREAM's ring byte address in sound RAM, bits 15-0.
#define SCSP_SOUND_E_RING_LO		0x1E	/* STREAM: bits 15-0 */
/* The song's commands (#107) use SA_HI and SA_LO for the song image's byte address in sound RAM (SONG_PLAY), SLOT for
 * the slot its voice 0 plays on (SONG_PLAY), FLAGS for SCSP_SOUND_F_LOOP (SONG_PLAY), and these: */
/// @brief Entry word at 0x0A: SONG_TEMPO's tempo, 8.8 fixed point.
#define SCSP_SOUND_E_TEMPO		0x0A	/* SONG_TEMPO: the tempo, 8.8 fixed point (scsp/song.h) */
/// @brief Entry word at 0x0A: SONG_TRACKS track-off bitmask, bits 31-16.
#define SCSP_SOUND_E_TRACKS_HI		0x0A	/* SONG_TRACKS: the tracks off, a bit each, bits 31-16 */
/// @brief Entry word at 0x0C: SONG_TRACKS track-off bitmask, bits 15-0.
#define SCSP_SOUND_E_TRACKS_LO		0x0C	/* SONG_TRACKS: bits 15-0 */
/* The feed's commands (#17) use SA_HI and SA_LO for the slot's part of the feed (FEED_OPEN, its byte address in sound
 * RAM), OCT, FNS, LEVEL and PAN as PLAY does (FEED_START), and these: */
/// @brief Entry word at 0x0A: FEED_OPEN's ring blocks, FEED_BLOCKS_MIN to _MAX.
#define SCSP_SOUND_E_FEED_BLOCKS	0x0A	/* FEED_OPEN: the ring's blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX */
/// @brief Entry word at 0x0C: FEED_OPEN's turn number returned in the part's status.
#define SCSP_SOUND_E_FEED_TURN		0x0C	/* FEED_OPEN: the number the driver gives back in the part's status */
/// @brief Entry word at 0x0E: FEED_OPEN's samples a block, SCSP_SOUND_FEED_BLOCK_MIN to SCSP_SOUND_RING_BLOCK.
#define SCSP_SOUND_E_FEED_SAMPLES	0x0E	/* FEED_OPEN: the samples of a block */
/// @brief Entry word at 0x0A: FEED_START's slot count keyed on at once, 1 or 2.
#define SCSP_SOUND_E_FEED_SLOTS		0x0A	/* FEED_START: the slots keyed on at once, 1 or 2, from SLOT up */
/// @brief Entry word at 0x0C: FEED_START's second slot DIPAN; PAN is the first slot's.
#define SCSP_SOUND_E_FEED_PAN_2		0x0C	/* FEED_START: the second slot's DIPAN (PAN is the first's) */
/* CHANGE (#999) carries the changes of up to SCSP_SOUND_CHANGES_MAX slots that play, SCSP_SOUND_CHANGE_SIZE bytes each
 * from E_CHANGES_AT, so that a frame's changes of every slot fit in the queue. Its E_SLOT is 0. */
/// @brief Entry word at 0x04: CHANGE's changes, 1 to SCSP_SOUND_CHANGES_MAX.
#define SCSP_SOUND_E_CHANGES		0x04	/* CHANGE: its changes, 1 to SCSP_SOUND_CHANGES_MAX */
/// @brief Byte offset of CHANGE's first change in a command entry.
#define SCSP_SOUND_E_CHANGES_AT		0x08	/* CHANGE: the first change; the others follow it */
/// @brief The changes one CHANGE command carries at most: 4.
#define SCSP_SOUND_CHANGES_MAX		4
/// @brief Size of one change in bytes (3 words).
#define SCSP_SOUND_CHANGE_SIZE		0x06
/// @brief Offset within a change of its slot (0 to 31) and SCSP_SOUND_CHANGE_* flags.
#define SCSP_SOUND_C_SLOT		0x00	/* the slot, 0 to 31, and what changes: SCSP_SOUND_CHANGE_* */
/// @brief Offset within a change of the slot's $10 word: OCT and FNS.
#define SCSP_SOUND_C_PITCH		0x02	/* the slot's $10 word, OCT and FNS (ST-077-R2 p. 73) */
/// @brief Offset within a change of the slot's DIPAN (high byte) and TL (low byte).
#define SCSP_SOUND_C_LEVEL		0x04	/* DIPAN in the high byte, TL in the low one (p. 72, 86) */
/// @brief The bits of a change's first word that are the slot.
#define SCSP_SOUND_C_SLOT_MASK		0x00FF
/// @brief Change flag: the slot's octave and frequency number.
#define SCSP_SOUND_CHANGE_PITCH		0x0100
/// @brief Change flag: the slot's TL and DIPAN.
#define SCSP_SOUND_CHANGE_LEVEL		0x0200

/* The commands. 0 is no command, so a cleared entry is never taken for one. */
/// @brief Command 0x0001: key a slot on with a sample, stopping it first if playing.
#define SCSP_SOUND_OP_PLAY		0x0001	/* key the slot on with the sample (keyed off first if it plays) */
/// @brief Command 0x0002: key a slot off; its envelope releases.
#define SCSP_SOUND_OP_STOP		0x0002	/* key the slot off: its envelope releases */
/// @brief Command 0x0003: set a slot's TL and DIPAN, playing or not.
#define SCSP_SOUND_OP_LEVEL		0x0003	/* the slot's TL and DIPAN, while it plays or not */
/// @brief Command 0x0004: set a slot's EFSDL and EFPAN for the DAC mix, #108.
#define SCSP_SOUND_OP_EFFECT		0x0004	/* the slot's EFSDL and EFPAN: the level and place in the DAC's
						 * mix of the DSP's output EFREG of the slot's number, or of an
						 * external input (ST-077-R2 p. 86-87); the slot's own sound and
						 * DISDL/DIPAN untouched (#108) */
/// @brief Command 0x0005: PLAY for a long sample via a ring the driver fills, #175.
#define SCSP_SOUND_OP_STREAM		0x0005	/* PLAY's, for a sample longer than a slot reaches: the slot plays
						 * the sample's ring, which the driver keeps filling from the sample
						 * (#175) */
/// @brief Command 0x0006: play a song image in sound RAM on slots from SLOT up, #107.
#define SCSP_SOUND_OP_SONG_PLAY		0x0006	/* play a song image loaded in sound RAM (scsp/song.h): its voices
						 * on the slots from SLOT up; a song playing stops first (#107) */
/// @brief Command 0x0007: stop the song, keying off its sounding voices.
#define SCSP_SOUND_OP_SONG_STOP		0x0007	/* stop the song: its sounding voices keyed off */
/// @brief Command 0x0008: set the song's tempo from the next tick on.
#define SCSP_SOUND_OP_SONG_TEMPO	0x0008	/* the song's tempo, from the next tick on */
/// @brief Command 0x0009: turn tracks off, keying off their sounding voices.
#define SCSP_SOUND_OP_SONG_TRACKS	0x0009	/* the tracks off: their sounding voices keyed off, their notes not
						 * keyed on until the track is on again */
/// @brief Command 0x000A: assign a slot to a feed part and clear the part's ring, #17.
#define SCSP_SOUND_OP_FEED_OPEN		0x000A	/* take the slot for its part of a feed, and clear the part's ring
						 * (#17) */
/// @brief Command 0x000B: key the feed's slots on at the same sample.
#define SCSP_SOUND_OP_FEED_START	0x000B	/* key the feed's slots on, all at the same sample */
/// @brief Command 0x000C: the pitch, or the level and place, or both, of up to 4 playing slots, #999.
#define SCSP_SOUND_OP_CHANGE		0x000C	/* the pitch, the level and place, or both, of up to
						 * SCSP_SOUND_CHANGES_MAX slots, while they play or not: nothing is
						 * keyed (#999) */
/// @brief Command 0x000D: set a slot's IMXL and ISEL, how much of it goes into the DSP and by which input, #1019.
#define SCSP_SOUND_OP_SEND		0x000D	/* the slot's IMXL and ISEL: how much of its sound goes into the DSP and
						 * by which MIXS (ST-077-R2 p. 85). It stays: no play changes it
						 * (#1019) */
/* Several slots keyed on at the same sample (#1064): a HOLD or HOLD_STREAM for each, then one START. KYONEX keys on every
 * slot whose KYONB is 1 (ST-077-R2 p. 35), and each slot keyed off writes it too, so a held slot's KYONB stays 0 until the
 * START. The SH-2 writes the whole group and only then moves HEAD on, once, past all of it: the driver takes every
 * command up to HEAD before it looks at its streams, its feeds or its song, so nothing comes between the first HOLD and the
 * START, and no slot is left held. */
/// @brief Command 0x000E: PLAY's, but the slot waits for the START to be keyed on, #1064.
#define SCSP_SOUND_OP_HOLD		0x000E	/* PLAY's entry: the slot keyed off if it plays and given its registers, and
						 * not keyed on: the START that follows does (#1064) */
/// @brief Command 0x000F: STREAM's, but the slot waits for the START to be keyed on, #1064.
#define SCSP_SOUND_OP_HOLD_STREAM	0x000F	/* STREAM's entry, held as HOLD's: its ring's first block is filled now */
/// @brief Command 0x0010: key on every held slot, all at the same sample, #1064.
#define SCSP_SOUND_OP_START		0x0010	/* key on every slot held, all with one KYONEX. Its E_SLOT is 0 */

/* The ring a long sample plays through (#175). LSA and LEA are 16-bit counts of samples from SA (ST-077-R2 p. 37),
 * so a slot reaches 65,536 samples of a sample. Moving SA on while the slot plays can't be done at a sample: the
 * manual doesn't say when a slot reads SA (the native reads it at every sample), and the 68000 can't time a write
 * to one. So the slot loops over a ring with SA, LSA and LEA fixed, and the driver copies the sample into the half
 * the slot has left. Two blocks of 4096 samples, the unit in which CA tells where a slot reads (p. 89), so the
 * driver sees which block the slot is in; LSA 0 and LEA at the end of the second block, and one sample more there,
 * the same as the ring's first (p. 38: the data at SA+LSA and at SA+LEA are the same). */
/// @brief 4096: samples per ring block, CA's unit (ST-077-R2 p. 89).
#define SCSP_SOUND_RING_BLOCK		4096	/* samples: CA's unit (ST-077-R2 p. 89) */
/// @brief 8192: LEA in samples, two blocks from SA to ring end.
#define SCSP_SOUND_RING_LEA		(2 * SCSP_SOUND_RING_BLOCK)
/// @brief 8193: ring samples, LEA plus one sample duplicating the first.
#define SCSP_SOUND_RING_SAMPLES		(SCSP_SOUND_RING_LEA + 1)

/* A feed (#17): a ring of 16-bit samples that a slot plays over and over while the SH-2 writes what comes next. The
 * sound is never in sound RAM whole, so it can come from the disc. A stereo feed is two parts, each with its slot.
 *
 * What the SH-2 doesn't write in time must be silence and not the ring's last lap, whatever the SH-2 is doing, so
 * it's the driver that makes it: it clears the whole ring when the part is opened, and then each block once the slot
 * has left it. Two counters, in blocks from the play's first and modulo 65536, are all the two CPUs share: ENTERED,
 * the block the slot is in, and CLEARED, the blocks cleared since the part was opened, the first lap's among them. The
 * SH-2 writes block n only when it is cleared (n < CLEARED) and, while the slot plays, at least one whole block ahead
 * of the slot (n >= ENTERED + 2), so neither CPU ever writes where the other does or where the slot reads. A block of
 * margin is at least 93 ms (SCSP_SOUND_RING_BLOCK samples at 44.1 kHz, a slot's fastest here), which covers what
 * the driver takes to see that the slot moved on, and the SH-2 to write a block.
 *
 * A part: its status, four words the driver writes, and the ring, its blocks and one sample more, the same as the
 * ring's first (p. 38, as a long sample's ring above); whoever writes the ring's first sample writes that one too.
 * LEA is at that sample, so the most blocks are the 15 whose samples 16 bits can count (p. 37). With fewer than 4 the
 * SH-2 would have no block to write in: the slot's, the next, and the one the driver is clearing.
 *
 * A block is CA's 4096 samples, or, for a small ring, any multiple of 256 under them (#1221). CA can't tell where a slot
 * is within 4096 samples, so for short blocks the driver counts time: the requests of the SCSP's timer A, one each 256
 * output samples (p. 92-94; the counts are write only), by the slot's own rate from the key on (p. 73), the slot and
 * the timer going by the same sample clock. The count is never ahead of the slot and at most a request and a pass of
 * the driver's loop behind it: ENTERED and CLEARED come that much later, and the block of margin is what covers it, so
 * a block is at least what the slot plays in two requests (scsp.h, scsp_sound_feed_start()). */
/// @brief 4: minimum feed blocks; fewer leaves no block for the SH-2 to write.
#define SCSP_SOUND_FEED_BLOCKS_MIN	4
/// @brief 15: maximum feed blocks, the most 16 bits can count.
#define SCSP_SOUND_FEED_BLOCKS_MAX	15
/// @brief 256: the fewest samples a feed's block can have, and what a short block is a multiple of.
#define SCSP_SOUND_FEED_BLOCK_MIN	256
/// @brief 512: the output samples of two of timer A's requests, the least a short block may last.
#define SCSP_SOUND_FEED_BLOCK_PLAYS	512
/// @brief Sound RAM bytes a feed part occupies with blocks of so many samples each.
/// @param blocks The number of ring blocks.
/// @param samples The samples of a block.
#define SCSP_SOUND_FEED_SHORT_PART_SIZE(blocks, samples) \
	(SCSP_SOUND_FEED_RING + (blocks) * (samples) * 2 + 4)
/// @brief Part status offset 0x00: FEED_OPEN's turn number once executed.
#define SCSP_SOUND_FEED_S_TURN		0x00	/* the FEED_OPEN's number once it's executed: the rest is that play's */
/// @brief Part status offset 0x02: the block the slot is in, modulo 65536.
#define SCSP_SOUND_FEED_S_ENTERED	0x02
/// @brief Part status offset 0x04: blocks cleared since the part was opened.
#define SCSP_SOUND_FEED_S_CLEARED	0x04
/// @brief Part offset 0x08: the ring, blocks of 16-bit samples plus one extra.
#define SCSP_SOUND_FEED_RING		0x08	/* the ring, from the part's first byte */
/// @brief Feed ring LEA in samples for a given block count.
/// @param blocks The number of ring blocks.
#define SCSP_SOUND_FEED_LEA(blocks)	((blocks) * SCSP_SOUND_RING_BLOCK)
/// @brief Sound RAM bytes a feed part occupies for a given block count.
/// @param blocks The number of ring blocks.
#define SCSP_SOUND_FEED_PART_SIZE(blocks) \
	(SCSP_SOUND_FEED_RING + SCSP_SOUND_FEED_LEA(blocks) * 2 + 4)	/* the last sample's word, and one unused */
/// @brief Sound RAM bytes a part of a feed of 8-bit samples occupies (FEED_OPEN's PCM8B flag, #1265): the ring and its
/// one sample more are bytes.
/// @param blocks The number of ring blocks.
#define SCSP_SOUND_FEED_PCM8_PART_SIZE(blocks) \
	(SCSP_SOUND_FEED_RING + SCSP_SOUND_FEED_LEA(blocks) + 4)	/* the last sample's byte, and three unused */

/* The slots whose EFSDL and EFPAN carry the SCSP's external digital input, the CD's audio: EXTS0 and EXTS1
 * (ST-077-R2 p. 80, p. 87: "EFSDL" and "EFPAN" set each EFREG and each EXTS). Table 4.31, which gives the
 * slots, is a picture lost in our copy of the manual; the console answered by ear (27-11-2026, #13,
 * sdk/tests/sound_console with SAROO 0.9): slot 16 alone carries the CD track's left channel and slot 17 alone its
 * right, as the emulator has them. //? With SAROO's CD audio, which replaces the CD block; the console's own CD
 * block's order isn't measured (docs/decisions.md). */
/// @brief The slot whose EFSDL and EFPAN carry the CD's left channel (slot 16).
#define SCSP_SOUND_EXTS0_SLOT		16	/* the CD's left channel */
/// @brief The slot whose EFSDL and EFPAN carry the CD's right channel (slot 17).
#define SCSP_SOUND_EXTS1_SLOT		17	/* the CD's right channel */

/* PLAY's flags. */
/// @brief PLAY flag: the sample's data is 8-bit; without it the data is 16-bit.
#define SCSP_SOUND_F_PCM8B		0x0001	/* 8-bit samples; 16-bit without it */
/// @brief PLAY flag: loop from LSA to LEA; without it the sample plays once.
/// @details For STREAM, this flag loops from the loop start to the sample's end instead.
#define SCSP_SOUND_F_LOOP		0x0002	/* the normal loop from LSA to LEA; one pass without it (STREAM: from
						 * the loop start to the sample's end) */

#endif /* !_JANUS_SCSP_SOUND_H_ */
