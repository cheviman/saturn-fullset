/**
 *    Name:         qoa_frames_test.h
 *    Description:  The QOA frames test's numbers (#369): the record its disc leaves in VDP2 VRAM and
 *                  sdk/tests/qoa_frames.py reads, and the walk over a file that the disc and the host share (walk.c).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef QOA_FRAMES_TEST_H
#define QOA_FRAMES_TEST_H

#include <stdint.h>

// The record, where tests/codecs has its own: VDP2 VRAM from this offset, 32-bit words.
#define QOAF_RECORD_OFFSET	0x5E000
// "QOAF"; "DONE", written last; "ADDR": an address error was taken, in the case at QOAF_W_CASE_NOW.
#define QOAF_MAGIC		0x514F4146UL
#define QOAF_DONE		0x444F4E45UL
#define QOAF_CRASHED		0x41444452UL
#define QOAF_W_MAGIC		0
#define QOAF_W_CASES		1
// The case being walked.
#define QOAF_W_CASE_NOW		2
#define QOAF_W_CASE0		3
// A case's words: the frames decoded whole, each channel's samples, their hash, and whether the walk ended in an
// error (1) or at the file's end (0).
#define QOAF_C_FRAMES		0
#define QOAF_C_SAMPLES		1
#define QOAF_C_HASH		2
#define QOAF_C_ERROR		3
#define QOAF_CASE_WORDS		4
#define QOAF_CASES_MAX		16
#define QOAF_W_DONE		(QOAF_W_CASE0 + QOAF_CASES_MAX * QOAF_CASE_WORDS)
#define QOAF_RECORD_WORDS	(QOAF_W_DONE + 1)

// FNV-1a, 32 bits (Fowler, Noll and Vo), over the samples in time order, the left one before the right, each high
// byte first: as tests/codecs.
#define QOAF_FNV_OFFSET		0x811C9DC5UL
#define QOAF_FNV_PRIME		0x01000193UL

// Walks a file as a program does, each frame where the one before says it ends, and decodes it all: the case's
// QOAF_CASE_WORDS words. file is 4-byte aligned, as qoa.h asks.
void walk(const uint8_t *file, uint32_t size, uint32_t *words);

#endif
