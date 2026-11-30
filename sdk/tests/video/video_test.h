/**
 *    Name:         video_test.h
 *    Description:  The video test's numbers (#50): the record its disc leaves in VDP2 VRAM for sdk/tests/video.py, and
 *                  the hash of the frames. Only numbers: the script reads it too.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VIDEO_TEST_H
#define VIDEO_TEST_H

// The record, where tests/jobs has its own: VDP2 VRAM from this offset, 32-bit words.
#define VIDEO_RECORD_OFFSET	0x5E000
#define VIDEO_MAGIC		0x56494445UL
#define VIDEO_DONE		0x444F4E45UL
#define VIDEO_W_MAGIC		0
#define VIDEO_W_CLIPS		1
#define VIDEO_W_CLOCK		2
#define VIDEO_W_CLOCK_DIV	3
#define VIDEO_W_CLIP		4
// A clip's words: whether it was decoded (1), its width and height, its frames and their hash, and the times, in FRT
// ticks: the start with the first frame, which is whole (an I frame), then every other frame and the longest of them.
#define VIDEO_C_OK		0
#define VIDEO_C_WIDTH		1
#define VIDEO_C_HEIGHT		2
#define VIDEO_C_FRAMES		3
#define VIDEO_C_HASH		4
#define VIDEO_C_START		5
#define VIDEO_C_DECODE		6
#define VIDEO_C_LONGEST		7
// The most bytes of heap the decoder had at once, and the bytes of stack it reached.
#define VIDEO_C_HEAP		8
#define VIDEO_C_STACK		9
#define VIDEO_CLIP_WORDS	10
#define VIDEO_CLIPS_MAX		8
#define VIDEO_W_DONE		(VIDEO_W_CLIP + VIDEO_CLIPS_MAX * VIDEO_CLIP_WORDS)
#define VIDEO_RECORD_WORDS	(VIDEO_W_DONE + 1)

// FNV-1a, 32 bits (Fowler, Noll and Vo), over each frame's bytes in the order the decoder keeps them, ffmpeg's
// yuv420p: the luma rows, then the two chroma planes' at half the size each way.
#define VIDEO_FNV_OFFSET	0x811C9DC5UL
#define VIDEO_FNV_PRIME		0x01000193UL

#endif
