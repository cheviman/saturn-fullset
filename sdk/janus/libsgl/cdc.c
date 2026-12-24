/**
 *    Name:         cdc.c
 *    Description:  SGL's five CDC functions (#935), the CD block's drive commands, from spec/sgl/cd.md
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The commands are Janus's (cd-block/cmd.h). What is SGL's here is a position's kinds, a play's structure and what each
 *    call returns.
 */

#include <stdint.h>

#include <cd-block.h>

#include "include/sega_cdc.h"

/* A command the CD block rejects (cd.md, CDC_CdPlay). */
#define CDC_ERROR_REJECT	(-5)
/* No answer in Janus's bound. //? What SGL returns then isn't measured. */
#define CDC_ERROR_NO_ANSWER	(-1)

_Static_assert(sizeof(cd_block_toc_t) == 102 * sizeof(uint32_t), "CDC_TgetToc's 102 longwords");

/* The 24 bits of a position (cd.md, CDC_CdInit's table). */
static uint32_t
_position(const CdcPos *position)
{
	switch (position->ptype) {
	case CDC_PTYPE_FAD:
		return CD_BLOCK_POSITION_FAD + (uint32_t)position->pbody.fad;
	case CDC_PTYPE_TNO:
		return CD_BLOCK_POSITION_TRACK(position->pbody.trkidx.tno, position->pbody.trkidx.idx);
	case CDC_PTYPE_NOCHG:
		return CD_BLOCK_POSITION_KEEP;
	case CDC_PTYPE_DFL:
	case CDC_PTYPE_END:
	default:
		/* //? Another kind isn't measured. */
		return CD_BLOCK_POSITION_DEFAULT;
	}
}

/* 0 for any command the block answered and didn't reject. Some of Janus's say with a negative result that the answer has
 * the drive with its tray open, no disc or an error, which CDC_GetCurStat says here. */
static int32_t
_returned(int ret)
{
	if (ret == CD_STATUS_REJECT) {
		return CDC_ERROR_REJECT;
	}
	return ((ret == 0) || ((ret <= -CD_STATUS_OPEN) && (ret >= -CD_STATUS_FATAL))) ? 0 : CDC_ERROR_NO_ANSWER;
}

int32_t
CDC_CdInit(int32_t flags, int32_t standby, int32_t ecc, int32_t retry)
{
	return _returned(cd_block_cmd_cd_system_init_all((uint8_t)flags, (uint16_t)standby, (uint8_t)ecc,
	    (uint8_t)retry));
}

int32_t
CDC_CdPlay(CdcPly *play)
{
	return _returned(cd_block_cmd_disk_range_play(play->pmode, _position(&play->start), _position(&play->end)));
}

int32_t
CDC_CdSeek(CdcPos *position)
{
	return _returned(cd_block_cmd_disk_position_seek(_position(position)));
}

int32_t
CDC_GetCurStat(CdcStat *stat)
{
	cd_block_status_t status;
	const int32_t ret = _returned(cd_block_cmd_status_get(&status));

	if (ret != 0) {
		return ret;
	}

	stat->status = status.cd_status;
	stat->report.flgrep = status.flag_and_repeat_count;
	stat->report.ctladr = status.ctrl_addr;
	stat->report.tno = status.track_number;
	stat->report.idx = status.index_number;
	stat->report.fad = (int32_t)status.fad;
	return 0;
}

int32_t
CDC_TgetToc(uint32_t *toc)
{
	return _returned(cd_block_toc_get((cd_block_toc_t *)(void *)toc));
}
