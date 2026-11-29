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

#ifndef _JANUS_SGL_SEGA_CDC_H_
#define _JANUS_SGL_SEGA_CDC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
#define CDC_PM_DFL 0

typedef struct {
	int32_t fad;
	int32_t size;
	uint8_t unit;
	uint8_t gap;
	uint8_t fn;
	uint8_t atr;
} CdcFile;

typedef struct {
	int32_t ptype;
	union {
		int32_t fad;
		struct {
			uint8_t tno;
			uint8_t idx;
		} trkidx;
	} pbody;
} CdcPos;

typedef struct {
	CdcPos start;
	CdcPos end;
	uint8_t pmode;
} CdcPly;

typedef struct {
	uint8_t status;
	struct {
		uint8_t flgrep;
		uint8_t ctladr;
		uint8_t tno;
		uint8_t idx;
		int32_t fad;
	} report;
} CdcStat;

typedef struct {
	uint8_t fn;
	uint8_t cn;
	uint8_t smmsk;
	uint8_t smval;
	uint8_t cimsk;
	uint8_t cival;
} CdcSubh;

enum CdcPosType {
	CDC_PTYPE_DFL = 0,
	CDC_PTYPE_FAD = 1,
	CDC_PTYPE_TNO = 2,
	CDC_PTYPE_NOCHG = 3,
	CDC_PTYPE_END = 4,
};

enum CdcStatus {
	CDC_ST_BUSY = 0,
	CDC_ST_PAUSE = 1,
	CDC_ST_STANDBY = 2,
	CDC_ST_PLAY = 3,
	CDC_ST_SEEK = 4,
	CDC_ST_SCAN = 5,
	CDC_ST_OPEN = 6,
	CDC_ST_NODISC = 7,
	CDC_ST_RETRY = 8,
	CDC_ST_ERROR = 9,
	CDC_ST_FATAL = 10,
	CDC_ST_PERI = 32,
	CDC_ST_TRNS = 64,
	CDC_ST_WAIT = 128,
	CDC_ST_REJECT = 255,
};

extern int32_t CDC_CdInit(int32_t, int32_t, int32_t, int32_t);
extern int32_t CDC_CdPlay(CdcPly *);
extern int32_t CDC_CdSeek(CdcPos *);
extern int32_t CDC_GetCurStat(CdcStat *);
extern int32_t CDC_TgetToc(uint32_t *);

#ifdef __cplusplus
}
#endif

#include "sega_cdc_macros.h"

#endif /* _JANUS_SGL_SEGA_CDC_H_ */
