/**
 *    Name:         cd-block_cdda.c
 *    Description:  The CD's audio (#108): the CD block plays a range of the disc's audio tracks, and their
 *                  samples go straight to the SCSP's external input; the SH-2 starts, pauses and stops it.
 *                  How loud it sounds is the SCSP's (scsp_sound_cdda_level_set()).
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <cd-block.h>

#include "cd-block-internal.h"

/* The commands, in CR1's high byte. //? No manual in our set describes the CD block's commands (Sega's
 * hardware manuals that CLAUDE.md allows don't cover it): their numbers and fields are those Janus's own
 * cd_block_cmd_disk_play() and cd_block_cmd_disk_seek() send (libyaul's), and the emulator's CD block reads
 * them the same (emu/src/system_bus/system_bus.cpp, Play Disc and Seek Disc, after Mednafen's cdb.c). */
#define CMD_PLAY_DISC		0x10
#define CMD_SEEK_DISC		0x11
#define CMD_SHIFT		8

/* A position in Play Disc and Seek Disc is 24 bits: CR1's or CR3's low byte and CR2 or CR4. With bit 23 clear it
 * is a track and an index (track in bits 15-8, index in 7-0); with it set, a FAD. */
#define POSITION_TRACK_SHIFT	8
/* The index a range starts on: 1, the track's first sample (index 0 is its pregap). */
#define INDEX_FIRST		1
/* The index a range ends after: the last one a track can have, so the range ends where the track does. */
#define INDEX_LAST		99

/* Seek Disc's two positions that aren't places on the disc: hold the pickup where it is, and stop the
 * motor (the emulator's Seek Disc: 0xFFFFFF pauses on the current sector, 0 stops). */
#define SEEK_PAUSE_HI		0x00FF
#define SEEK_PAUSE_LO		0xFFFF
#define SEEK_STOP		0x0000

/* Play Disc's mode, CR3's high byte: the repeat count in its low nibble, read when bits 6-4 are clear
 * (the emulator's Play Disc). */
#define PLAY_MODE_REPEAT_MASK	0x0F

/* The response's status, CR1's high byte: 0xFF when the CD block refused the command. */
#define STATUS_SHIFT		8

static int
_command(uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	cd_block_regs_t regs;
	cd_block_regs_t status;

	regs.hirq_mask = 0;
	regs.cr1 = cr1;
	regs.cr2 = cr2;
	regs.cr3 = cr3;
	regs.cr4 = cr4;

	int ret = cd_block_cmd_execute(&regs, &status);

	if (ret != 0) {
		return ret;
	}

	if ((status.cr1 >> STATUS_SHIFT) == CD_STATUS_REJECT) {
		return CD_BLOCK_CDDA_ERROR_REJECTED;
	}

	return 0;
}

int
cd_block_cdda_play(uint8_t first, uint8_t last, uint8_t repeat)
{
	if (first < CD_BLOCK_CDDA_TRACK_FIRST || last > CD_BLOCK_CDDA_TRACK_LAST || last < first ||
	    repeat > CD_BLOCK_CDDA_REPEAT_FOREVER) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	/* PEND is the end of the range: cleared before the play, so a program can wait for it. As
	 * cd_block_cmd_disk_play() clears it (writing 0 clears a HIRQ bit, 1 leaves it). */
	MEMORY_WRITE_AND(16, CD_BLOCK(HIRQ), ~PEND);
	MEMORY_WRITE_OR(16, CD_BLOCK(HIRQ), CMOK);

	/* By track and index, not by FAD: the range starts at the first track's index 1 and ends when the last
	 * track ends, which is where the disc's subcode says the next track starts (its pregap, index 0). A FAD
	 * range would end at the next track's index 1, from the TOC, and play its pregap too. */
	return _command((CMD_PLAY_DISC << CMD_SHIFT),
	    (uint16_t)((first << POSITION_TRACK_SHIFT) | INDEX_FIRST),
	    (uint16_t)((repeat & PLAY_MODE_REPEAT_MASK) << CMD_SHIFT),
	    (uint16_t)((last << POSITION_TRACK_SHIFT) | INDEX_LAST));
}

int
cd_block_cdda_pause(void)
{
	return _command((CMD_SEEK_DISC << CMD_SHIFT) | SEEK_PAUSE_HI, SEEK_PAUSE_LO, 0, 0);
}

int
cd_block_cdda_stop(void)
{
	return _command((CMD_SEEK_DISC << CMD_SHIFT) | SEEK_STOP, SEEK_STOP, 0, 0);
}
