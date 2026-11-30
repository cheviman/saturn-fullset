/**
 *    Name:         codecs_test.h
 *    Description:  The codecs test's numbers (#50): the record the discs leave in VDP2 VRAM and sdk/tests/audio_codecs.py
 *                  reads, the samples decoded at a time, the hash, and the 68000 program's words in sound RAM. Only
 *                  numbers: the SH-2's compiler, the 68000's and the host's read it, and the script.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CODECS_TEST_H
#define CODECS_TEST_H

// The samples of each channel decoded at a time, and timed: whole QOA slices (20 samples), about a block of Vorbis.
#define CODECS_PIECE		1020

// The record, where tests/jobs has its own: VDP2 VRAM from this offset, 32-bit words.
#define CODECS_RECORD_OFFSET	0x5E000
#define CODECS_MAGIC		0x434F4443UL
#define CODECS_DONE		0x444F4E45UL
#define CODECS_W_MAGIC		0
#define CODECS_W_CLIPS		1
#define CODECS_W_CLOCK		2
#define CODECS_W_CLOCK_DIV	3
#define CODECS_W_CLIP		4
// A clip's words: whether it was decoded (1), what the file says, what came out (each channel's samples, and the
// hash of them all), and the times, in FRT ticks: starting, which is opening the file and decoding the first piece,
// where a decoder may still be making its tables (Tremor makes its codebooks there), then decoding the rest, and of
// the rest the piece that took the longest. The 68000's clip is one time, in CODECS_C_DECODE, its start 0.
#define CODECS_C_OK		0
#define CODECS_C_RATE		1
#define CODECS_C_CHANNELS	2
#define CODECS_C_SAMPLES	3
#define CODECS_C_HASH		4
#define CODECS_C_START		5
#define CODECS_C_DECODE		6
#define CODECS_C_PIECE		7
// The most bytes of heap the decoder had at once, and the bytes of stack it reached.
#define CODECS_C_HEAP		8
#define CODECS_C_STACK		9
#define CODECS_CLIP_WORDS	10
#define CODECS_CLIPS_MAX	8
#define CODECS_W_DONE		(CODECS_W_CLIP + CODECS_CLIPS_MAX * CODECS_CLIP_WORDS)
#define CODECS_RECORD_WORDS	(CODECS_W_DONE + 1)

// FNV-1a, 32 bits (Fowler, Noll and Vo), over the samples in time order, the left one before the right, each high
// byte first.
#define CODECS_FNV_OFFSET	0x811C9DC5UL
#define CODECS_FNV_PRIME	0x01000193UL

// The 68000 program's mailbox in sound RAM, past its vectors (1 KB): longwords, each written by one CPU.
#define CODECS_M68K_MAILBOX	0x400
// The SH-2's: where the QOA file is, its bytes, what to do, and the command's number, written last: a number the
// 68000 hasn't answered is a new command. It is under 65536, so the SH-2's one 16-bit write of it is all of it.
#define CODECS_M_FILE		0
#define CODECS_M_SIZE		1
#define CODECS_M_COMMAND	2
#define CODECS_M_NUMBER		3
// The 68000's: each channel's samples (0 when the file could not be decoded), their hash when it was asked for, and
// the last command's number, written last.
#define CODECS_M_SAMPLES	4
#define CODECS_M_HASH		5
#define CODECS_M_ANSWER		6
#define CODECS_MAILBOX_WORDS	8
#define CODECS_COMMAND_TIME	1
#define CODECS_COMMAND_HASH	2

#endif
