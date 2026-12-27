/**
 *    Name:         feed_dma_test.h
 *    Description:  The numbers of the test of a feed's samples by the SCU's DMA (#1070): the cases and the record the disc
 *                  leaves in VDP2 VRAM for sdk/tests/feed_dma.py. Only numbers: the script reads it too.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *                  27-12-2026 (0.2.0: the record out of the bank dbgio writes)
 *    Author:       Sebastian Toyos
 */

#ifndef FEED_DMA_TEST_H
#define FEED_DMA_TEST_H

// The sound: a channel's samples are an LCG's high halves, from its seed, and it is played round and round.
#define FD_SOURCE		32768
#define FD_SEED_LEFT		0x10700001UL
#define FD_SEED_RIGHT		0x10700002UL
#define FD_LCG_MUL		1103515245UL
#define FD_LCG_ADD		12345UL
// The ring: 8 blocks of SCSP_SOUND_RING_BLOCK samples a channel.
#define FD_BLOCKS		8
// What a program writes a field at 44.1 kHz: 735.7 samples an NTSC field, rounded up to a multiple of 4.
#define FD_PIECE		736

// How a case writes: from work RAM-H; with SCU DMA level 0 taken by a transfer of the program's; from the V-blank-out's
// handler; from work RAM-L; the right channel, or both, from an odd word; a play that is stopped with its DMA running.
#define FD_HOW_PLAIN		0
#define FD_HOW_BUSY		1
#define FD_HOW_HANDLER		2
#define FD_HOW_LWRAM		3
#define FD_HOW_RIGHT_ODD	4
#define FD_HOW_ODD		5
#define FD_HOW_STOP		6
// And the ones that play and are timed, with the field's uploads: nothing written, for the time of the rest; the feed
// written before the VDP1's list is sent, and after.
#define FD_HOW_NONE		7
#define FD_HOW_TIMED		8
#define FD_HOW_TIMED_AFTER	9

// A timed case's fields: every other one is measured, and in the others the blocks written are read back.
#define FD_FIELDS		120
// What a timed case has ahead before it starts, in pieces.
#define FD_AHEAD_PIECES		20
// The field's uploads: tables of the VDP1's list (20H bytes each) by vdp1_sync_cmdt_put(), and bytes to VDP2 VRAM by
// vdp_dma_enqueue().
#define FD_VDP1_TABLES		256
#define FD_VDP2_BYTES		8192

// The record, 32-bit words from here in VDP2 VRAM: bank A1, past the field's upload. dbgio's text is in B1
// (kernel/dbgio/dbgio.h).
#define FD_RECORD_OFFSET	0x50000
#define FD_MAGIC		0x46444D41UL
// The back screen's one colour, in A1's last word: green when every case is right by the disc's own page, red when not.
#define FD_BACK_SCREEN_OFFSET	0x5FFFE
#define FD_BACK_RIGHT		0xA100
#define FD_BACK_WRONG		0x8010
#define FD_DONE			0x444F4E45UL
#define FD_W_MAGIC		0
#define FD_W_DONE		1
#define FD_W_CASES		2
// The rounds of the idle loop in a whole field with nothing else to do.
#define FD_W_BARE		3
#define FD_W_CASE		4
// A case's words: its channels, whether its DMA is on, its piece and how; the line of its first failure, 0 with none;
// dma_samples; the blocks read back, and the ones that couldn't be; each channel's hash of them; the sample at LEA of
// each; and for a timed one the fields measured, the rounds of the idle loop in them, the microseconds inside
// scsp_sound_feed_write(), and the underruns.
#define FD_C_CHANNELS		0
#define FD_C_DMA		1
#define FD_C_PIECE		2
#define FD_C_HOW		3
#define FD_C_FAILED		4
#define FD_C_DMA_SAMPLES	5
#define FD_C_SEEN		6
#define FD_C_MISSED		7
#define FD_C_HASH		8
#define FD_C_LEA		10
#define FD_C_FIELDS		12
#define FD_C_ROUNDS		13
#define FD_C_WRITE_US		14
#define FD_C_UNDERRUNS		15
#define FD_CASE_WORDS		16
#define FD_CASES_MAX		32

// FNV-1a over 32-bit words.
#define FD_FNV_OFFSET		2166136261UL
#define FD_FNV_PRIME		16777619UL

#endif // FEED_DMA_TEST_H
