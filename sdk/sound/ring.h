/**
 *    Name:         ring.h
 *    Description:  Janus's sound driver: a long sample's stream and the copy of the sample into its ring (#175,
 *                  #1136). driver.c's, apart so that sdk/tests/sound_copy runs the same code on every alignment.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_SOUND_RING_H
#define JANUS_SOUND_RING_H

#include <stdint.h>
#include <stdbool.h>

/* A stream (#175): a sample longer than a slot reaches (LSA and LEA are 16-bit counts from SA, p. 37), played
 * through its ring (scsp/sound.h). The slot loops over the ring with SA, LSA and LEA fixed, and the driver copies the
 * sample into the block of the ring the slot has left, so nothing of the slot changes while it plays. */
typedef struct stream {
	uint32_t source;	/* the sample's byte address in sound RAM */
	uint32_t length;	/* in samples */
	uint32_t loop_start;	/* in samples, with loop */
	uint32_t next;		/* the next of the sample's samples to copy into the ring */
	uint32_t ring;		/* the ring's byte address in sound RAM */
	uint16_t active;
	uint16_t pcm8b;
	uint16_t loop;
	uint16_t block;		/* the ring's block (0 or 1) the slot was in at the last look */
	uint16_t fill;		/* the block being refilled, or FILL_NONE */
	uint16_t filled;	/* samples of it written so far */
	uint16_t silent;	/* the refill began past a one-pass sample's end: all of it is silence */
	uint16_t zeros;		/* block fills in a row that were all past a one-pass sample's end */
	uint16_t ca_new;	/* CA has given 0 since the key on: what it gives now is this play's (#403) */
} stream_t;

/* The moves of a refill (#1136). The copy is what limits how many long samples stream at once, so it is written in
 * asm: the C loops it was made GCC emit seven or eight instructions a sample (lea, movea, addq, move, move, cmpa,
 * bne), 56 clocks of a 16-bit sample and 64 of an 8-bit one. sdk/tests/sound_copy.py reads these loops in the built
 * driver and fails if they change.
 *
 * op, per times over, then a dbf: turns turns of it, 0 is none. per * a move's clocks + 10 is a turn's (M68000 8-/16-/
 * 32-Bit Microprocessors User's Manual, M68000UM: Table 8-2, p. 8-2, move.b and move.w (An)+,(An)+ 12 clocks and
 * Dn,(An)+ 8; Table 8-3, p. 8-3, move.l (An)+,(An)+ 20 and Dn,(An)+ 12; Table 8-9, p. 8-7, DBcc taken 10). So a turn
 * of eight move.l is 170 clocks for 16 samples of 16 bits, 10.6 a sample. A movem of as many registers would cost
 * about the same.
 *
 * On the bus: a move.b and a move.w each take one read and one write of sound RAM, a move.l two of each, so words and
 * longs move two bytes a bus cycle and bytes one. The 68000 takes a word or a long at any even address and faults on
 * an odd one (M68000UM, 6.3.10). //? The waits the SCSP adds to each access on the console aren't measured: the
 * manual's figures are with none. */
#define MOVE_TURNS(op, per, to, from, turns) \
	__asm__ volatile ("bra.s 2f\n1:\n\t.rept " #per "\n\t" op " (%1)+,(%0)+\n\t.endr\n2:\n\tdbf %2,1b" \
		: "+a" (to), "+a" (from), "+d" (turns) : : "cc", "memory")
#define ZERO_TURNS(op, per, to, turns) \
	__asm__ volatile ("bra.s 2f\n1:\n\t.rept " #per "\n\t" op " %2,(%0)+\n\t.endr\n2:\n\tdbf %1,1b" \
		: "+a" (to), "+d" (turns) : "d" ((uint32_t)0) : "cc", "memory")

/* Longs to a turn of the unrolled loops (MOVE_TURNS' per, which has to be written as a number), and its bytes. */
#define TURN_BYTES		32	/* 8 longs */
#define TURN_BYTES_APART	8	/* 8 bytes */

/* Copy bytes bytes of sound RAM from address f to address d. By longs where both are even or both odd (then one
 * byte first): every 16-bit sample, whose addresses are even. An 8-bit sample's and its ring's can be one of each,
 * after a loop back to an odd loop start, and then it goes by bytes, 13.25 clocks a sample. */
static __attribute__((noinline)) void
ring_copy(uint32_t d, uint32_t f, uint16_t bytes)
{
	uint8_t *to = (uint8_t *)(uintptr_t)d;
	const uint8_t *from = (const uint8_t *)(uintptr_t)f;
	uint16_t turns;

	if ((d ^ f) & 1) {
		turns = bytes / TURN_BYTES_APART;
		MOVE_TURNS("move.b", 8, to, from, turns);
		turns = bytes % TURN_BYTES_APART;
		MOVE_TURNS("move.b", 1, to, from, turns);
		return;
	}
	if ((f & 1) && bytes != 0) {
		*to++ = *from++;
		bytes--;
	}
	turns = bytes / TURN_BYTES;
	MOVE_TURNS("move.l", 8, to, from, turns);
	turns = (bytes % TURN_BYTES) / 4;
	MOVE_TURNS("move.l", 1, to, from, turns);
	turns = (bytes & 2) / 2;
	MOVE_TURNS("move.w", 1, to, from, turns);
	turns = bytes & 1;
	MOVE_TURNS("move.b", 1, to, from, turns);
}

/* Write bytes bytes of zeros at sound RAM address d: silence, in either width. From a data register: a clr reads
 * the address before it writes it (M68000PRM, p. 4-74). */
static __attribute__((noinline)) void
ring_zero(uint32_t d, uint16_t bytes)
{
	uint8_t *to = (uint8_t *)(uintptr_t)d;
	uint16_t turns;

	if ((d & 1) && bytes != 0) {
		*to++ = 0;
		bytes--;
	}
	turns = bytes / TURN_BYTES;
	ZERO_TURNS("move.l", 8, to, turns);
	turns = (bytes % TURN_BYTES) / 4;
	ZERO_TURNS("move.l", 1, to, turns);
	turns = (bytes & 2) / 2;
	ZERO_TURNS("move.w", 1, to, turns);
	turns = bytes & 1;
	ZERO_TURNS("move.b", 1, to, turns);
}

/* Copy count of the sample's samples into the ring from the ring's sample first, the sample going on where the last
 * copy left it. With the loop, the sample's last sample is the loop's first again (scsp.h), so the copy goes back
 * to the loop start when it reaches the last one: what the slot plays is the sample's samples to the last but one,
 * then the loop's over and over, as a slot's own loop plays them (LEA the same point as LSA, p. 38). Without it,
 * silence after the sample's end. True when the one pass was already over before the call: all of it silence.
 *
 * It copies in runs, each as far as the sample's end or loop point, with nothing but the copy in the loop
 * (ring_copy()). Measured on #175's test (the native's 68000): a copy that tested the end at every sample kept up
 * with one stream but not with two (0.75 and 0.625 at once), whose slots read the last lap's samples where the refill
 * hadn't reached yet. */
static bool
stream_copy(stream_t *s, uint16_t first, uint16_t count)
{
	const bool silence_start = (!s->loop && s->next == s->length);
	/* Where a run stops: the last sample with the loop (the copy goes back to the loop start there), the end
	 * without it. */
	const uint32_t stop = s->loop ? s->length - 1 : s->length;
	/* A sample's bytes, as a shift. */
	const uint16_t width = s->pcm8b ? 0 : 1;

	while (count != 0) {
		if (s->next == stop) {
			if (!s->loop)
				break;
			s->next = s->loop_start;
		}
		uint32_t run = stop - s->next;
		if (run > count)
			run = count;
		const uint16_t n = (uint16_t)run;

		ring_copy(s->ring + ((uint32_t)first << width), s->source + (s->next << width), (uint16_t)(n << width));
		first += n;
		count -= n;
		s->next += n;
	}

	/* Past a one-pass sample's end: silence for the rest. */
	if (count != 0)
		ring_zero(s->ring + ((uint32_t)first << width), (uint16_t)(count << width));
	return silence_start;
}

#endif
