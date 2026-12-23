/**
 *    Name:         sound_ca.h
 *    Description:  The CA probe (#403): where its 68000 program puts what it read, in sound RAM, for the SH-2 to
 *                  show and for sound_ca.py to read. Included by both CPUs' programs and read by sound_ca.py.
 *    Version:      0.2.0
 *    Created:      05-12-2026
 *    Modified:     23-12-2026 (0.2.0: CA after a write to MSLC, #990)
 *    Author:       Sebastian Toyos
 *
 *    Everything is a 16-bit word, the 68000's own and the width the SH-2 reads sound RAM in, big-endian as both
 *    CPUs see it. A value counted past 65535 is two words, the high one first.
 */

#ifndef SOUND_CA_H
#define SOUND_CA_H

/* The probe's sound RAM: its program from 0, the sample it plays, its results, and its stack at the top (the link
 * script puts the stack pointer at the end of sound RAM; 4 KB is far more than it takes). Byte addresses. */
#define SCA_SAMPLE		0x10000
#define SCA_RESULTS		0x7E000

/* The sample: 16-bit, SCA_SAMPLE_SAMPLES long, played with the normal loop from its first sample to its last, so CA
 * goes 0, 1, 2, 3 and back to 0 (ST-077-R2 p. 89: a unit of 4096 samples). */
#define SCA_BLOCK		4096
#define SCA_SAMPLE_SAMPLES	(4 * SCA_BLOCK)

/* The results' words, from SCA_RESULTS. */
#define SCA_W_MAGIC		0	/* SCA_MAGIC once the program runs */
#define SCA_W_STATE		1	/* SCA_STATE_RUNNING, then SCA_STATE_DONE */
#define SCA_W_MODEL		2	/* the model's stale reads (SCA_MODEL_STALE), 0 for the probe as the console runs it */
#define SCA_W_CASES		8	/* the first case's words, SCA_CASE_WORDS each, SCA_CASES of them */

#define SCA_MAGIC		0xCA03
#define SCA_STATE_RUNNING	0x0001
#define SCA_STATE_DONE		0x00D0

/* The cases, in the order the program runs them:
 *  - SCA_CASE_CONTROL: slot SCA_SLOT_CONTROL, never keyed on since power on, keyed on: what a CA with no play
 *    before it gives right after a key on.
 *  - SCA_CASE_RELEASED: slot SCA_SLOT_RELEASED played until CA is 2, keyed off, left SCA_RELEASE_TICKS ticks for its
 *    release to end, and keyed on again: a play stopped and replayed later, as the driver's STOP then PLAY.
 *  - SCA_CASE_AT_ONCE: slot SCA_SLOT_AT_ONCE played until CA is 2, keyed off and on again at once: a play replaced
 *    while it sounds, as the driver's slot_prepare() does (key off, registers, key on). */
#define SCA_CASES		3
#define SCA_CASE_CONTROL	0
#define SCA_CASE_RELEASED	1
#define SCA_CASE_AT_ONCE	2

/* The slots. The US BIOS keys only slot 0 on at boot (the native's --scsp-keys record, BIOS 1.01a (U)), so slot 31 has
 * never played when the probe starts. //? The other BIOSes' slots weren't looked at. */
#define SCA_SLOT_CONTROL	31
#define SCA_SLOT_RELEASED	1
#define SCA_SLOT_AT_ONCE	2

/* The CA the replayed slots are played to, and how long the released one waits: 8 ticks of timer A, 2,048 samples
 * (46 ms), far past the fastest release (RR 0x1F). */
#define SCA_CA_PLAYED		2
#define SCA_RELEASE_TICKS	8

/* A case's words, from SCA_W_CASES + case * SCA_CASE_WORDS. After the key on the probe reads the slot's word at $408
 * over and over, as fast as its loop goes, for SCA_READ_TICKS ticks of timer A (6,144 samples, more than CA's first
 * unit, so a CA that came to 0 late would be seen to). It keeps the first read and each read whose CA differs from
 * the one before it: the change's read number (from 0, the first after the key on) and the tick it was in. */
#define SCA_C_SLOT		0
#define SCA_C_CA_BEFORE		1	/* the slot's CA in the read before its key off (control: before its key on) */
#define SCA_C_FIRST		2	/* the whole $408 word of the first read after the key on */
#define SCA_C_READS		3	/* two words: the reads made */
#define SCA_C_CHANGES		5	/* how many changes are kept, at most SCA_CHANGES_MAX; the first read is one */
#define SCA_C_LOST		6	/* the changes past SCA_CHANGES_MAX, not kept */
#define SCA_C_CA_KEY_ON		7	/* the slot's CA in the read right before its key on: the old value to look for */
#define SCA_C_TICK_READ		8	/* two words: the number of the read its first tick came at */
#define SCA_C_CHANGE		10	/* the changes, SCA_CHANGE_WORDS each */
#define SCA_CHANGES_MAX		24
#define SCA_CHANGE_WORDS	4	/* the CA, the read's number (two words) and the tick it was in */
#define SCA_CASE_WORDS		(SCA_C_CHANGE + SCA_CHANGES_MAX * SCA_CHANGE_WORDS)

#define SCA_READ_TICKS		24
/* A read's time: the loop's reads from its first tick to its last, (SCA_C_READS - SCA_C_TICK_READ) / (SCA_READ_TICKS
 * - 1) a tick, measured in the case's own loop and not in another one, which the compiler builds differently (the
 * first build's calibration loop, with nothing done with CA, went 1.8 times as fast on the native). */
/* Timer A requests every 256 samples counting from 0 with the prescaler at 0 (sdk/sound/slot.h). */
#define SCA_TICK		256

/* CA after MSLC changes (#990): slot SCA_SLOT_FROM at CA SCA_CA_PLAYED and slot SCA_SLOT_TO, keyed on then, at CA 0,
 * both playing. SCA_MSLC_TRIALS times, MSLC is left on one of them for two samples or more, written with the other, one
 * way and the other by turns, and $408 is read SCA_MSLC_READS times as close together as the 68000 can (a move and a
 * dbra), all of them within the block both slots are in. Kept: the first read that gives the new slot's CA, from 0;
 * SCA_MSLC_READS where none did. */
#define SCA_SLOT_FROM		3
#define SCA_SLOT_TO		4
#define SCA_MSLC_TRIALS		48
#define SCA_MSLC_READS		64
#define SCA_W_MSLC		(SCA_W_CASES + SCA_CASES * SCA_CASE_WORDS)
#define SCA_M_MIN		0	/* the soonest and the latest of the trials' first reads */
#define SCA_M_MAX		1
#define SCA_M_SUM		2	/* their sum */
#define SCA_M_NEVER		3	/* the trials no read of which gave it */
#define SCA_M_PASSES		4	/* times SCA_MSLC_READS reads were made in SCA_M_TICKS ticks of timer A: a read's time */
#define SCA_M_BACK		5	/* the trials where a read gave the old slot's CA after one that gave the new's */
#define SCA_MSLC_WORDS		6
#define SCA_M_TICKS		8

#define SCA_RESULTS_WORDS	(SCA_W_MSLC + SCA_MSLC_WORDS)

#endif /* !SOUND_CA_H */
