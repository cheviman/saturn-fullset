/**
 *    Name:         feed_short_test.h
 *    Description:  The numbers of the test of feeds with short blocks (#1221), read by the disc and by
 *                  sdk/tests/feed_short.py.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FEED_SHORT_TEST_H
#define FEED_SHORT_TEST_H

#define FS_VOICES		4
/* A voice's ring: 7,180 bytes of sound RAM (SCSP_SOUND_FEED_SHORT_PART_SIZE), in the ticket's 8 KB. */
#define FS_BLOCKS		7
#define FS_BLOCK		512
#define FS_RING_BYTES_MAX	8192
/* The voices begin one after another while the others go on, so many frames apart, the first at FS_FIRST_FRAME. */
#define FS_FIRST_FRAME		10
#define FS_APART		23
/* The slices a voice decodes in a frame at most: 640 samples, where 11,025 Hz plays 184. */
#define FS_SLICES		32
/* The frames after a voice's last sample was written, with nothing written and the slot keyed on: more than two laps of
 * the ring, 325 ms each. */
#define FS_LINGER		60
#define FS_FRAMES_MAX		600

/* The record in VDP2 VRAM: longs from this offset. */
#define FS_RECORD_OFFSET	0x40000
#define FS_MAGIC		0x46534831
#define FS_W_MAGIC		0
#define FS_W_DONE		1
#define FS_W_FRAMES		2
#define FS_W_PART_BYTES		3
#define FS_W_VOICE		8	/* FS_VOICE_WORDS a voice */
#define FS_VOICE_WORDS		4
#define FS_V_UNDERRUNS		0
#define FS_V_WRITTEN		1
#define FS_V_START_FRAME	2
#define FS_V_ERROR		3
#define FS_DONE			0x646F6E65

#endif
