/**
 *    Name:         cd-block_cdda.c
 *    Description:  The CD's audio (#108): the CD block plays a range of the disc's audio tracks, and their
 *                  samples go straight to the SCSP's external input; the SH-2 starts, pauses and stops it.
 *                  How loud it sounds is the SCSP's (scsp_sound_cdda_level_set()).
 *    Version:      0.5.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *                  14-12-2026 (0.2.0: the TOC, a track's cue and the CD player's exit, #561)
 *                  20-12-2026 (0.3.0: an audio CD's track 1, checked against the TOC, #902)
 *                  24-12-2026 (0.3.1: __cd_block_drive_halt(), from cd-block_read.c, #1023)
 *                  27-12-2026 (0.4.0: a play from a place inside a track, #1092)
 *                  29-12-2026 (0.5.0: the CD player's exit stops the slave and clears its notification, #1205)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <bios.h>
#include <cd-block.h>
#include <cpu/intc.h>
#include <cpu/map.h>

#include <cpu-internal.h>
#include <smpc-internal.h>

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
/* Its high byte, in CR1's or CR3's low one. */
#define POSITION_HIGH_SHIFT	16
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
/* Its bit 7: the pickup doesn't move. While the drive plays, the play's range and repeat count change and the audio
 * goes on where it is; otherwise the drive seeks to the start as with any play. The emulator's Play Disc, after
 * Mednafen's cdb.c (StartSeek's no_pickup_change). //? Not measured on the console: one that ignored it would take the
 * track from its start. */
#define PLAY_MODE_PICKUP_KEEP	0x80

/* A TOC longword's low 24 bits, the start's FAD, and where the lead-out's is: after the 99 tracks and the first and
 * last track's (cd-block.h, CD_BLOCK_TOC_ENTRIES). */
#define TOC_FAD_MASK		0x00FFFFFFUL
#define TOC_LEAD_OUT		(CD_BLOCK_TOC_ENTRIES - 1)
/* The status report's CONTROL and ADR as a TOC longword's high byte has them, so CD_BLOCK_TOC_DATA tells data. */
#define CONTROL_ADR_SHIFT	24

/* The response's status, CR1's high byte: 0xFF when the CD block refused the command. */
#define STATUS_SHIFT		8

/* A cue's index: 0, the track's pregap, as SGL's SYS_CheckTrack seeks (system.md: 1100 0200 0000 0000 for track
 * 2). */
#define INDEX_PREGAP		0
/* The TOC's longwords come as words, high one first, through the data transfer register (16 bits wide, as
 * cd-block_init.c reads it). */
#define TOC_WORD_SHIFT		16
/* What SGL's SYS_Exit writes to HIRQ first (system.md, SYS_Exit): writing 0 clears a bit, 1 leaves it. //? Which
 * flags those are is not named in our set. */
#define CD_PLAYER_EXIT_HIRQ	0x0BE1
/* FTCSR's ICF (SH7604 hardware manual 11.2.5, p. 301): the input capture flag a slave's notification sets. */
#define FTCSR_ICF		0x80
/* Every interrupt level masked. */
#define MASK_ALL		15
/* Initialize CD System's parameters in SGL's SYS_Exit: all 0 (system.md: "CDC_CdInit with zeros"), where Janus's
 * cd_block_cmd_cd_system_init() gives CR4 1. //? What CR4's bits mean is not in our set. */
#define CMD_GET_STATUS		0x00
#define CMD_INIT_CD_SYSTEM	0x04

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

/* Whether the disc's track is an audio track, by its TOC longword's CONTROL (cd-block.h, CD_BLOCK_TOC_DATA). */
static int
_track_audio_check(uint8_t track)
{
	cd_block_toc_t toc;
	int ret = cd_block_toc_get(&toc);

	if (ret != 0) {
		return ret;
	}

	const uint32_t entry = toc.entries[track - CD_BLOCK_TOC_TRACK_FIRST];

	if ((entry == CD_BLOCK_TOC_ABSENT) || ((entry & CD_BLOCK_TOC_DATA) != 0)) {
		return CD_BLOCK_CDDA_ERROR_ABSENT;
	}

	return 0;
}

int
cd_block_cdda_play(uint8_t first, uint8_t last, uint8_t repeat)
{
	if (first < CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST || last > CD_BLOCK_CDDA_TRACK_LAST || last < first ||
	    repeat > CD_BLOCK_CDDA_REPEAT_FOREVER) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	/* Track 1 is a program's data on its own disc and the music on an audio CD (#902: the console's own drive with
	 * a music CD in it, reached through a SAROO, saroo.h). The TOC tells them apart: CONTROL's data bit (IEC 60908).
	 * //? From track 2 on the range goes as it is: whether the CD block plays a data track past track 1 as audio is
	 * not measured, and a program's own disc has its music there. */
	if (first == CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST) {
		const int ret = _track_audio_check(first);

		if (ret != 0) {
			return ret;
		}
	}

	/* PEND is the end of the range: cleared before the play, so a program can wait for it. As
	 * cd_block_cmd_disk_play() clears it. */
	cd_block_hirq_clear(PEND);

	/* By track and index, not by FAD: the range starts at the first track's index 1 and ends when the last
	 * track ends, which is where the disc's subcode says the next track starts (its pregap, index 0). A FAD
	 * range would end at the next track's index 1, from the TOC, and play its pregap too. */
	return _command((CMD_PLAY_DISC << CMD_SHIFT),
	    (uint16_t)((first << POSITION_TRACK_SHIFT) | INDEX_FIRST),
	    (uint16_t)((repeat & PLAY_MODE_REPEAT_MASK) << CMD_SHIFT),
	    (uint16_t)((last << POSITION_TRACK_SHIFT) | INDEX_LAST));
}

int
cd_block_cdda_place_get(cd_block_cdda_place_t *place)
{
	assert(place != NULL);

	cd_block_status_t status;
	const int ret = cd_block_cmd_status_get(&status);

	if (ret != 0) {
		return ret;
	}

	/* A stopped drive reports FFH in every field, and the lead-out is no track. */
	if ((status.track_number < CD_BLOCK_TOC_TRACK_FIRST) || (status.track_number > CD_BLOCK_TOC_TRACK_LAST) ||
	    ((((uint32_t)status.ctrl_addr << CONTROL_ADR_SHIFT) & CD_BLOCK_TOC_DATA) != 0)) {
		return CD_BLOCK_CDDA_ERROR_ABSENT;
	}

	place->fad = status.fad;
	place->track = status.track_number;

	return 0;
}

int
cd_block_cdda_place_play(const cd_block_cdda_place_t *place)
{
	assert(place != NULL);

	if ((place->track < CD_BLOCK_TOC_TRACK_FIRST) || (place->track > CD_BLOCK_TOC_TRACK_LAST)) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	cd_block_toc_t toc;
	const int ret = cd_block_toc_get(&toc);

	if (ret != 0) {
		return ret;
	}

	const uint32_t entry = toc.entries[place->track - CD_BLOCK_TOC_TRACK_FIRST];

	if ((entry == CD_BLOCK_TOC_ABSENT) || ((entry & CD_BLOCK_TOC_DATA) != 0)) {
		return CD_BLOCK_CDDA_ERROR_ABSENT;
	}

	/* A start by FAD takes an end by FAD, given as the number of sectors: the CD block rejects one by track
	 * (spec/sgl/cd.md, CDC_CdPlay). The track ends where the next one starts, or the lead-out: that is the next one's
	 * index 1, so its pregap is in the range until cd_block_cdda_place_repeat() gives the end by track. */
	const uint32_t next = (place->track < CD_BLOCK_TOC_TRACK_LAST) ? toc.entries[place->track] : CD_BLOCK_TOC_ABSENT;
	const uint32_t end = ((next != CD_BLOCK_TOC_ABSENT) ? next : toc.entries[TOC_LEAD_OUT]) & TOC_FAD_MASK;

	if (place->fad >= end) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	const uint32_t start = CD_BLOCK_POSITION_FAD | place->fad;
	const uint32_t count = CD_BLOCK_POSITION_FAD | (end - place->fad);

	cd_block_hirq_clear(PEND);

	return _command((uint16_t)((CMD_PLAY_DISC << CMD_SHIFT) | (start >> POSITION_HIGH_SHIFT)), (uint16_t)start,
	    (uint16_t)(count >> POSITION_HIGH_SHIFT), (uint16_t)count);
}

int
cd_block_cdda_place_repeat(const cd_block_cdda_place_t *place, uint8_t repeat)
{
	assert(place != NULL);

	if (repeat > CD_BLOCK_CDDA_REPEAT_FOREVER) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	/* The rest of the track ended before this call saw it play: the whole track's passes are what is left. */
	if ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & PEND) != 0) {
		if (repeat == 0) {
			return 0;
		}

		return cd_block_cdda_play(place->track, place->track,
		    (repeat == CD_BLOCK_CDDA_REPEAT_FOREVER) ? repeat : (uint8_t)(repeat - 1));
	}

	cd_block_status_t status;
	const int ret = cd_block_cmd_status_get(&status);

	if (ret != 0) {
		return ret;
	}

	/* Sent while the drive still seeks, the play below would move the pickup to the track's start. */
	if ((status.cd_status & CD_BLOCK_STATUS_CODE_MASK) != CD_STATUS_PLAY) {
		return CD_BLOCK_CDDA_WAIT;
	}

	/* One play can't do both: a range is repeated from its own start (the emulator's CD block, after Mednafen's), so
	 * the first play's would come back to the place. */
	return _command((CMD_PLAY_DISC << CMD_SHIFT),
	    (uint16_t)((place->track << POSITION_TRACK_SHIFT) | INDEX_FIRST),
	    (uint16_t)((PLAY_MODE_PICKUP_KEEP | (repeat & PLAY_MODE_REPEAT_MASK)) << CMD_SHIFT),
	    (uint16_t)((place->track << POSITION_TRACK_SHIFT) | INDEX_LAST));
}

int
cd_block_cdda_pause(void)
{
	return _command((CMD_SEEK_DISC << CMD_SHIFT) | SEEK_PAUSE_HI, SEEK_PAUSE_LO, 0, 0);
}

void
__cd_block_drive_halt(void)
{
	(void)cd_block_cdda_pause();

	for (uint32_t i = 0; i < CD_BLOCK_HALT_TRIES; i++) {
		cd_block_status_t status;

		if ((cd_block_cmd_status_get(&status) == 0) && __cd_block_status_stopped(status.cd_status)) {
			break;
		}
	}
}

int
cd_block_cdda_stop(void)
{
	return _command((CMD_SEEK_DISC << CMD_SHIFT) | SEEK_STOP, SEEK_STOP, 0, 0);
}

int
cd_block_toc_get(cd_block_toc_t *toc)
{
	assert(toc != NULL);

	int ret = cd_block_cmd_toc_get(NULL, NULL);

	if (ret != 0) {
		return ret;
	}

	for (uint32_t k = 0; k < CD_BLOCK_TOC_ENTRIES; k++) {
		const uint32_t high = MEMORY_READ(16, CD_BLOCK(DTR));
		const uint32_t low = MEMORY_READ(16, CD_BLOCK(DTR));

		toc->entries[k] = (high << TOC_WORD_SHIFT) | low;
	}

	return cd_block_cmd_data_transfer_end();
}

int
cd_block_cdda_track_cue(uint8_t track)
{
	if ((track < CD_BLOCK_TOC_TRACK_FIRST) || (track > CD_BLOCK_TOC_TRACK_LAST)) {
		return CD_BLOCK_CDDA_ERROR_ARGUMENT;
	}

	/* Whatever transfer was going on ends first (system.md, SYS_CheckTrack: 75H and 06H). Their statuses don't stop
	 * the cue: with no transfer going on there is nothing to end. */
	(void)cd_block_cmd_file_abort();
	(void)cd_block_cmd_data_transfer_end();

	cd_block_toc_t toc;
	int ret = cd_block_toc_get(&toc);

	if (ret != 0) {
		return ret;
	}

	/* An audio track only: SGL's SYS_Exit-like end came for track 1, the data, on a disc with nothing else
	 * (system.md). //? Whether a data track on a disc that has audio ones too counts is not measured. */
	const uint32_t entry = toc.entries[track - CD_BLOCK_TOC_TRACK_FIRST];

	if ((entry == CD_BLOCK_TOC_ABSENT) || ((entry & CD_BLOCK_TOC_DATA) != 0)) {
		return CD_BLOCK_CDDA_ERROR_ABSENT;
	}

	return _command((CMD_SEEK_DISC << CMD_SHIFT), (uint16_t)((track << POSITION_TRACK_SHIFT) | INDEX_PREGAP), 0, 0);
}

void
cd_block_cd_player_exit(void)
{
	MEMORY_WRITE(16, CD_BLOCK(HIRQ), CD_PLAYER_EXIT_HIRQ);

	/* The statuses don't stop the exit: the CD player is the BIOS's, which takes the CD block as it finds it. */
	(void)_command((CMD_GET_STATUS << CMD_SHIFT), 0, 0, 0);
	(void)_command((CMD_INIT_CD_SYSTEM << CMD_SHIFT), 0, 0, 0);
	(void)cd_block_cmd_file_abort();

	/* The slave's notification taken down (#1205): the CD player opens the master's input capture interrupt after its
	 * clock change, and with the flag still up the master would take it without end. The SH7604 clears it by itself, as
	 * the clock change goes through the standby mode (14.4.1 and table 14.3, pp. 389-390).
	 * //? So this is only for an emulator with no standby mode, as saturn-chevoz f3ef7547 (its issue 387).
	 * The slave goes off first: one still running would set the flag again after the clear. With the interrupts masked,
	 * so none of the program's runs from here to the player, which starts with them masked as well as open. */
	cpu_intc_mask_set(MASK_ALL);
	/* Not smpc_smc_sshoff_call(): with this CPU's interrupts masked an INTBACK may never end by itself */
	__smpc_smc_stop_send(SMPC_SMC_SSHOFF);
	__cpu_dual_slave_stopped();

	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	/* A read, then a write with the bit at 0: that is how the flag is cleared (11.2.5, p. 301) */
	cpu_ioregs->ftcsr &= (uint8_t)~FTCSR_ICF;

	bios_cd_player_execute();
}
