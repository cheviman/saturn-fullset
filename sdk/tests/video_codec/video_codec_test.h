/**
 *    Name:         video_codec_test.h
 *    Description:  The video codec test's numbers (#50): the record its disc leaves in VDP2 VRAM for
 *                  sdk/tests/video_codec.py, and the hash of the frames. Only numbers: the script reads it too.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VIDEO_CODEC_TEST_H
#define VIDEO_CODEC_TEST_H

// The record: VDP2 VRAM from this offset, in bank B0, which neither the bitmap nor dbgio writes. 32-bit words.
#define VC_RECORD_OFFSET	0x50000
#define VC_MAGIC		0x56434443UL
#define VC_DONE			0x444F4E45UL
#define VC_W_MAGIC		0
#define VC_W_CLIPS		1
#define VC_W_CLOCK		2
#define VC_W_CLOCK_DIV		3
#define VC_W_DONE		4
#define VC_W_CLIP		8
// A clip's words: whether all its frames were decoded (1), its width, height and format, its frames, and the times
// in FRT ticks: every frame decoded on the master alone (the sum and the longest), then split between the two SH-2,
// and the copy of the frame to VDP2 VRAM by the CPU and by the SCU's DMA; the frames whose hash is not the PC's, and
// the first of them; then every frame's hash.
#define VC_C_OK			0
#define VC_C_WIDTH		1
#define VC_C_HEIGHT		2
#define VC_C_FORMAT		3
#define VC_C_FRAMES		4
#define VC_C_ALONE		5
#define VC_C_ALONE_LONGEST	6
#define VC_C_SPLIT		7
#define VC_C_SPLIT_LONGEST	8
#define VC_C_COPY_CPU		9
#define VC_C_COPY_DMA		10
#define VC_C_WRONG		11
#define VC_C_FIRST_WRONG	12
#define VC_C_HASHES		16
#define VC_FRAMES_MAX		96
#define VC_CLIP_WORDS		(VC_C_HASHES + VC_FRAMES_MAX)
#define VC_CLIPS_MAX		8
#define VC_RECORD_WORDS		(VC_W_CLIP + VC_CLIPS_MAX * VC_CLIP_WORDS)

// FNV-1a, 32 bits (Fowler, Noll and Vo), over a frame's bytes as they are in memory: satvideo decode --hashes.
#define VC_FNV_OFFSET		0x811C9DC5UL
#define VC_FNV_PRIME		0x01000193UL

#endif
