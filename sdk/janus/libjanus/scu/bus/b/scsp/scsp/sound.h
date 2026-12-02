/**
 *    Name:         sound.h
 *    Description:  The mailbox between the SH-2's sound API (scsp_sound_*, scsp.h) and Janus's 68000 sound
 *                  driver (sdk/sound): where it is in sound RAM, its words, and the commands it carries.
 *                  Read by both compilers, so it holds only numbers: no types, no libc.
 *    Version:      0.5.0
 *    Created:      23-11-2026
 *    Modified:     02-12-2026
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

/* Sound RAM as both CPUs address it from the 68000's side: 512 KB from address 0 (the 68000's map,
 * emu/src/m68k/m68k.cpp, and sdk/cmake/m68k-sound-ram.ld), with the SCSP's MEM4MB at 1 (ST-077-R2 p. 5). */
#define SCSP_SOUND_RAM_SIZE		0x080000

/* The mailbox: right after the 68000's vector table (256 longwords, 1 KB), in the driver's image, so the
 * copy that loads the driver also clears it. The driver's vectors.sx puts it there and stops the build if
 * it lands anywhere else. */
#define SCSP_SOUND_MAILBOX		0x000400

/* The mailbox's words, from SCSP_SOUND_MAILBOX. */
#define SCSP_SOUND_MB_DRIVER_END	0x00	/* long, in the image: the first byte past the driver (its code,
						 * data, stack and .bss); samples go from there up */
#define SCSP_SOUND_MB_VERSION		0x04	/* in the image: SCSP_SOUND_VERSION */
#define SCSP_SOUND_MB_READY		0x06	/* 68000: SCSP_SOUND_READY once its start-up is done, 0 before */
#define SCSP_SOUND_MB_HEAD		0x08	/* SH-2: the entry it fills next */
#define SCSP_SOUND_MB_TAIL		0x0A	/* 68000: the entry it executes next */
#define SCSP_SOUND_MB_DONE		0x0C	/* 68000: commands executed, modulo 65536: the acknowledgement */
#define SCSP_SOUND_MB_REFUSED		0x0E	/* 68000: commands it took off the queue and refused (an unknown
						 * opcode or slot), modulo 65536 */
#define SCSP_SOUND_MB_QUEUE		0x10	/* the first entry */

#define SCSP_SOUND_QUEUE_LENGTH		16	/* entries; one stays empty, so 15 commands can wait */
#define SCSP_SOUND_ENTRY_SIZE		0x20	/* 16 words an entry */
#define SCSP_SOUND_MAILBOX_SIZE		(SCSP_SOUND_MB_QUEUE + SCSP_SOUND_QUEUE_LENGTH * SCSP_SOUND_ENTRY_SIZE)

#define SCSP_SOUND_VERSION		0x0004	/* 2: EFFECT (#108); 3: STREAM (#175); 4: the SONG_* commands (#107). The
						 * FEED_* ones (#17) are still 4: satasset makes songs only for its
						 * own number, and they change nothing that a song uses */
#define SCSP_SOUND_READY		0x5244	/* "RD" */

/* An entry's words, from the entry's first byte. A command uses the ones it names; the driver reads no
 * other. */
#define SCSP_SOUND_E_OP			0x00	/* SCSP_SOUND_OP_* */
#define SCSP_SOUND_E_SLOT		0x02	/* 0 to 31 */
#define SCSP_SOUND_E_FLAGS		0x04	/* PLAY: SCSP_SOUND_F_* */
#define SCSP_SOUND_E_SA_HI		0x06	/* PLAY, STREAM: the sample's byte address in sound RAM, bits 19-16 */
#define SCSP_SOUND_E_SA_LO		0x08	/* PLAY, STREAM: bits 15-0 */
#define SCSP_SOUND_E_LSA		0x0A	/* PLAY: the loop start, in samples from SA; STREAM: its bits 15-0 */
#define SCSP_SOUND_E_LEA		0x0C	/* PLAY: the loop end (or the end), in samples from SA */
#define SCSP_SOUND_E_OCT		0x0E	/* PLAY: the octave, -8 to 7, as a 16-bit two's complement */
#define SCSP_SOUND_E_FNS		0x10	/* PLAY: the frequency number, 0 to 1023 */
#define SCSP_SOUND_E_LEVEL		0x12	/* PLAY, LEVEL: the slot's TL, 0 (loudest) to 255; EFFECT: its
						 * EFSDL, 0 (nothing) to 7 */
#define SCSP_SOUND_E_PAN		0x14	/* PLAY, LEVEL: the slot's DIPAN, 0 to 31; EFFECT: its EFPAN, 0 to
						 * 31 */
#define SCSP_SOUND_E_LENGTH_HI		0x16	/* STREAM: the sample's length in samples, bits 31-16 */
#define SCSP_SOUND_E_LENGTH_LO		0x18	/* STREAM: bits 15-0 */
#define SCSP_SOUND_E_LOOP_HI		0x1A	/* STREAM: the loop start's bits 31-16 (bits 15-0 in LSA) */
#define SCSP_SOUND_E_RING_HI		0x1C	/* STREAM: the ring's byte address in sound RAM, bits 19-16 */
#define SCSP_SOUND_E_RING_LO		0x1E	/* STREAM: bits 15-0 */
/* The song's commands (#107) use SA_HI and SA_LO for the song image's byte address in sound RAM (SONG_PLAY), SLOT for
 * the slot its voice 0 plays on (SONG_PLAY), FLAGS for SCSP_SOUND_F_LOOP (SONG_PLAY), and these: */
#define SCSP_SOUND_E_TEMPO		0x0A	/* SONG_TEMPO: the tempo, 8.8 fixed point (scsp/song.h) */
#define SCSP_SOUND_E_TRACKS_HI		0x0A	/* SONG_TRACKS: the tracks off, a bit each, bits 31-16 */
#define SCSP_SOUND_E_TRACKS_LO		0x0C	/* SONG_TRACKS: bits 15-0 */
/* The feed's commands (#17) use SA_HI and SA_LO for the slot's part of the feed (FEED_OPEN, its byte address in sound
 * RAM), OCT, FNS, LEVEL and PAN as PLAY does (FEED_START), and these: */
#define SCSP_SOUND_E_FEED_BLOCKS	0x0A	/* FEED_OPEN: the ring's blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX */
#define SCSP_SOUND_E_FEED_TURN		0x0C	/* FEED_OPEN: the number the driver gives back in the part's status */
#define SCSP_SOUND_E_FEED_SLOTS		0x0A	/* FEED_START: the slots keyed on at once, 1 or 2, from SLOT up */
#define SCSP_SOUND_E_FEED_PAN_2		0x0C	/* FEED_START: the second slot's DIPAN (PAN is the first's) */

/* The commands. 0 is no command, so a cleared entry is never taken for one. */
#define SCSP_SOUND_OP_PLAY		0x0001	/* key the slot on with the sample (keyed off first if it plays) */
#define SCSP_SOUND_OP_STOP		0x0002	/* key the slot off: its envelope releases */
#define SCSP_SOUND_OP_LEVEL		0x0003	/* the slot's TL and DIPAN, while it plays or not */
#define SCSP_SOUND_OP_EFFECT		0x0004	/* the slot's EFSDL and EFPAN: the level and place in the DAC's
						 * mix of the DSP's output EFREG of the slot's number, or of an
						 * external input (ST-077-R2 p. 86-87); the slot's own sound and
						 * DISDL/DIPAN untouched (#108) */
#define SCSP_SOUND_OP_STREAM		0x0005	/* PLAY's, for a sample longer than a slot reaches: the slot plays
						 * the sample's ring, which the driver keeps filling from the sample
						 * (#175) */
#define SCSP_SOUND_OP_SONG_PLAY		0x0006	/* play a song image loaded in sound RAM (scsp/song.h): its voices
						 * on the slots from SLOT up; a song playing stops first (#107) */
#define SCSP_SOUND_OP_SONG_STOP		0x0007	/* stop the song: its sounding voices keyed off */
#define SCSP_SOUND_OP_SONG_TEMPO	0x0008	/* the song's tempo, from the next tick on */
#define SCSP_SOUND_OP_SONG_TRACKS	0x0009	/* the tracks off: their sounding voices keyed off, their notes not
						 * keyed on until the track is on again */
#define SCSP_SOUND_OP_FEED_OPEN		0x000A	/* take the slot for its part of a feed, and clear the part's ring
						 * (#17) */
#define SCSP_SOUND_OP_FEED_START	0x000B	/* key the feed's slots on, all at the same sample */

/* The ring a long sample plays through (#175). LSA and LEA are 16-bit counts of samples from SA (ST-077-R2 p. 37),
 * so a slot reaches 65,536 samples of a sample. Moving SA on while the slot plays can't be done at a sample: the
 * manual doesn't say when a slot reads SA (the native reads it at every sample), and the 68000 can't time a write
 * to one. So the slot loops over a ring with SA, LSA and LEA fixed, and the driver copies the sample into the half
 * the slot has left. Two blocks of 4096 samples, the unit in which CA tells where a slot reads (p. 89), so the
 * driver sees which block the slot is in; LSA 0 and LEA at the end of the second block, and one sample more there,
 * the same as the ring's first (p. 38: the data at SA+LSA and at SA+LEA are the same). */
#define SCSP_SOUND_RING_BLOCK		4096	/* samples: CA's unit (ST-077-R2 p. 89) */
#define SCSP_SOUND_RING_LEA		(2 * SCSP_SOUND_RING_BLOCK)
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
 * SH-2 would have no block to write in: the slot's, the next, and the one the driver is clearing. */
#define SCSP_SOUND_FEED_BLOCKS_MIN	4
#define SCSP_SOUND_FEED_BLOCKS_MAX	15
#define SCSP_SOUND_FEED_S_TURN		0x00	/* the FEED_OPEN's number once it's executed: the rest is that play's */
#define SCSP_SOUND_FEED_S_ENTERED	0x02
#define SCSP_SOUND_FEED_S_CLEARED	0x04
#define SCSP_SOUND_FEED_RING		0x08	/* the ring, from the part's first byte */
#define SCSP_SOUND_FEED_LEA(blocks)	((blocks) * SCSP_SOUND_RING_BLOCK)
#define SCSP_SOUND_FEED_PART_SIZE(blocks) \
	(SCSP_SOUND_FEED_RING + SCSP_SOUND_FEED_LEA(blocks) * 2 + 4)	/* the last sample's word, and one unused */

/* The slots whose EFSDL and EFPAN carry the SCSP's external digital input, the CD's audio: EXTS0 and EXTS1
 * (ST-077-R2 p. 80, p. 87: "EFSDL" and "EFPAN" set each EFREG and each EXTS). Table 4.31, which gives the
 * slots, is a picture lost in our copy of the manual; the console answered by ear (27-11-2026, #13,
 * sdk/tests/sound_console with SAROO 0.9): slot 16 alone carries the CD track's left channel and slot 17 alone its
 * right, as the emulator has them. //? With SAROO's CD audio, which replaces the CD block; the console's own CD
 * block's order isn't measured (docs/decisions.md). */
#define SCSP_SOUND_EXTS0_SLOT		16	/* the CD's left channel */
#define SCSP_SOUND_EXTS1_SLOT		17	/* the CD's right channel */

/* PLAY's flags. */
#define SCSP_SOUND_F_PCM8B		0x0001	/* 8-bit samples; 16-bit without it */
#define SCSP_SOUND_F_LOOP		0x0002	/* the normal loop from LSA to LEA; one pass without it (STREAM: from
						 * the loop start to the sample's end) */

#endif /* !_JANUS_SCSP_SOUND_H_ */
