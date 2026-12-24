/**
 *    Name:         sega_cdc.h
 *    Description:  SGL's header of this name, the 28 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

/**
 * @file
 * @brief SGL's header of this name, the 28 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SEGA_CDC_H_
#define _JANUS_SGL_SEGA_CDC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
/** The value 0: a constant of sega_cdc.h; libsgl's code doesn't use it. */
#define CDC_PM_DFL 0

/** A struct with int32_t fields fad and size and uint8_t fields unit, gap, fn and atr; libsgl's code doesn't use it. */
typedef struct {
	/** A member of CdcFile of type int32_t, named fad; libsgl's code doesn't read it. */
	int32_t fad;
	/** A member of CdcFile of type int32_t, named size; libsgl's code doesn't read it. */
	int32_t size;
	/** A member of CdcFile of type uint8_t, named unit; libsgl's code doesn't read it. */
	uint8_t unit;
	/** A member of CdcFile of type uint8_t, named gap; libsgl's code doesn't read it. */
	uint8_t gap;
	/** A member of CdcFile of type uint8_t, named fn; libsgl's code doesn't read it. */
	uint8_t fn;
	/** A member of CdcFile of type uint8_t, named atr; libsgl's code doesn't read it. */
	uint8_t atr;
} CdcFile;

/**
 * A struct with an int32_t ptype and a pbody union of an int32_t fad or a struct with uint8_t tno and idx; libsgl's
 * code doesn't name it.
 */
typedef struct {
	/** A member of CdcPos of type int32_t, named ptype; libsgl's code doesn't read it. */
	int32_t ptype;
	union {
		/** A member of CdcPos.pbody's union of type int32_t, named fad; libsgl's code doesn't read it. */
		int32_t fad;
		struct {
			/**
			 * A member of CdcPos.pbody.trkidx of type uint8_t, named tno; libsgl's code doesn't read it.
			 */
			uint8_t tno;
			/**
			 * A member of CdcPos.pbody.trkidx of type uint8_t, named idx; libsgl's code doesn't read it.
			 */
			uint8_t idx;
		} trkidx; /**<
		 * A member of CdcPos.pbody's union: a struct with uint8_t tno and uint8_t idx; libsgl's code doesn't
		 * read it.
		 */
	} pbody; /**<
	 * A member of CdcPos: a union of an int32_t fad or a struct with uint8_t tno and idx; libsgl's code doesn't
	 * read it.
	 */
} CdcPos;

/**
 * A struct with a start and an end of type CdcPos and a pmode of type uint8_t; libsgl's code reads its start and end
 * members.
 */
typedef struct {
	/** A member of CdcPly of type CdcPos, named start; scroll.c:1058 reads it. */
	CdcPos start;
	/** A member of CdcPly of type CdcPos, named end; list.c:244 and list.c:271 reference it in a list structure. */
	CdcPos end;
	/** A member of CdcPly of type uint8_t, named pmode; libsgl's code doesn't read it. */
	uint8_t pmode;
} CdcPly;

/**
 * A struct with a uint8_t status and a report struct of uint8_t flgrep, ctladr, tno and idx and an int32_t fad;
 * libsgl's code doesn't use it.
 */
typedef struct {
	/** A member of CdcStat of type uint8_t, named status; libsgl's code doesn't read it. */
	uint8_t status;
	struct {
		/** A member of CdcStat.report of type uint8_t, named flgrep; libsgl's code doesn't read it. */
		uint8_t flgrep;
		/** A member of CdcStat.report of type uint8_t, named ctladr; libsgl's code doesn't read it. */
		uint8_t ctladr;
		/** A member of CdcStat.report of type uint8_t, named tno; libsgl's code doesn't read it. */
		uint8_t tno;
		/** A member of CdcStat.report of type uint8_t, named idx; libsgl's code doesn't read it. */
		uint8_t idx;
		/** A member of CdcStat.report of type int32_t, named fad; libsgl's code doesn't read it. */
		int32_t fad;
	} report; /**<
	 * A member of CdcStat: an anonymous struct with flgrep, ctladr, tno, idx and fad fields; libsgl's code doesn't
	 * read it.
	 */
} CdcStat;

/** A struct with uint8_t members fn, cn, smmsk, smval, cimsk and cival; libsgl's code doesn't use it. */
typedef struct {
	/** A member of CdcSubh of type uint8_t, named fn; libsgl's code doesn't read it. */
	uint8_t fn;
	/** A member of CdcSubh of type uint8_t, named cn; libsgl's code doesn't read it. */
	uint8_t cn;
	/** A uint8_t member of CdcSubh, named smmsk; libsgl's code doesn't read it. */
	uint8_t smmsk;
	/** A uint8_t member of CdcSubh, named smval; libsgl's code doesn't read it. */
	uint8_t smval;
	/** A uint8_t member of CdcSubh, named cimsk; libsgl's code doesn't read it. */
	uint8_t cimsk;
	/** A uint8_t member of CdcSubh, named cival; libsgl's code doesn't read it. */
	uint8_t cival;
} CdcSubh;

/** Position-type codes for a CdcPos member; libsgl's code doesn't use them. */
enum CdcPosType {
	/** The value 0 in CdcPosType: the disc's start or end in a play, and a stop of the drive in a seek. */
	CDC_PTYPE_DFL = 0,
	/** The value 1 in CdcPosType: the position is a frame address, in pbody.fad. */
	CDC_PTYPE_FAD = 1,
	/** The value 2 in CdcPosType: the position is a track and an index, in pbody.trkidx. */
	CDC_PTYPE_TNO = 2,
	/** The value 3 in CdcPosType: the play before's start or end, or the pickup's place in a seek. */
	CDC_PTYPE_NOCHG = 3,
	/** The value 4 in CdcPosType; libsgl's code doesn't use it. */
	CDC_PTYPE_END = 4,
};

/** Status codes for a CdcStat member; libsgl's code doesn't use them. */
enum CdcStatus {
	/** The value 0 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_BUSY = 0,
	/** The value 1 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_PAUSE = 1,
	/** The value 2 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_STANDBY = 2,
	/** The value 3 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_PLAY = 3,
	/** The value 4 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_SEEK = 4,
	/** The value 5 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_SCAN = 5,
	/** The value 6 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_OPEN = 6,
	/** The value 7 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_NODISC = 7,
	/** The value 8 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_RETRY = 8,
	/** The value 9 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_ERROR = 9,
	/** The value 10 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_FATAL = 10,
	/** The value 32 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_PERI = 32,
	/** The value 64 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_TRNS = 64,
	/** The value 128 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_WAIT = 128,
	/** The value 255 in CdcStatus; libsgl's code doesn't use it. */
	CDC_ST_REJECT = 255,
};

/**
 * Gives the CD block its settings: the flags, the seconds until the drive stops in pause, and the ECC's and the read's
 * tries. The block stops what it does and clears its buffer and filters when flag 0 is set, and the call waits for that
 * to end.
 *
 * @return 0, or -5 when the CD block rejects the command, or -1 with no answer.
 *
 * ### Example
 * @code{.c}
 * // the arguments are the program's own
 * extern int32_t arg1;
 * extern int32_t arg2;
 * extern int32_t arg3;
 * extern int32_t arg4;
 * int32_t result = CDC_CdInit(arg1, arg2, arg3, arg4);
 * @endcode
 */
extern int32_t CDC_CdInit(int32_t, int32_t, int32_t, int32_t);
/**
 * Plays from one position to another: each a frame address, a track and index, the block's own (CDC_PTYPE_DFL) or the
 * play before's (CDC_PTYPE_NOCHG). pmode is the repeats, 0 to 14 or 15 without end; 80H more keeps the pickup where it
 * is. It returns when the CD block has the command, with the drive still on its way.
 *
 * @return 0, or -5 when the CD block rejects the command (a play backwards), or -1 with no answer.
 *
 * ### Example
 * @code{.c}
 * extern CdcPly arg1[]; // the program's own
 * int32_t result = CDC_CdPlay(arg1);
 * @endcode
 */
extern int32_t CDC_CdPlay(CdcPly *);
/**
 * Moves the pickup to a position and leaves the drive in pause there; CDC_PTYPE_DFL stops the drive, and
 * CDC_PTYPE_NOCHG pauses a play where it is.
 *
 * @return 0, or -5 when the CD block rejects the command, or -1 with no answer.
 *
 * ### Example
 * @code{.c}
 * extern CdcPos arg1[]; // the program's own
 * int32_t result = CDC_CdSeek(arg1);
 * @endcode
 */
extern int32_t CDC_CdSeek(CdcPos *);
/**
 * Fills the structure with the drive's state and the position its report has: flags and repeats, control and address,
 * track, index and frame address.
 *
 * @return 0, or -1 with no answer.
 *
 * ### Example
 * @code{.c}
 * extern CdcStat arg1[]; // the program's own
 * int32_t result = CDC_GetCurStat(arg1);
 * @endcode
 */
extern int32_t CDC_GetCurStat(CdcStat *);
/**
 * Copies the disc's table of contents: 102 longwords, one for each of 99 tracks (FFFFFFFFH when there is none), the
 * first track, the last one and the lead-out.
 *
 * @return 0, or -1 with no answer.
 *
 * ### Example
 * @code{.c}
 * extern uint32_t arg1[]; // the program's own
 * int32_t result = CDC_TgetToc(arg1);
 * @endcode
 */
extern int32_t CDC_TgetToc(uint32_t *);

#ifdef __cplusplus
}
#endif

#include "sega_cdc_macros.h"

#endif /* _JANUS_SGL_SEGA_CDC_H_ */
