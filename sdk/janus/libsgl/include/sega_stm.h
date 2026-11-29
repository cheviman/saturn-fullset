/**
 *    Name:         sega_stm.h
 *    Description:  SGL's header of this name, the 4 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_STM_H_
#define _JANUS_SGL_SEGA_STM_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sega_gfs.h"

#ifdef __cplusplus
extern "C" {
#endif

struct stmobj;

typedef struct stmobj StmObj;

typedef StmObj *StmHn;

typedef int32_t (*StmTrFunc)(void *, StmHn, int32_t);

struct stmobj {
	void *grp;
	struct stmobj *alias;
	struct stmobj *sfadlst;
	struct stmobj *fltlst;
	GfsHn gfs;
	GfsFlow *flow;
	int32_t (*trfunc)(void *, struct stmobj *, int32_t);
	void *obj;
	uint32_t *trsrc;
	int32_t adlt;
	int32_t trfad;
	uint8_t atr;
	uint8_t svrstat;
};

#ifdef __cplusplus
}
#endif

#endif /* _JANUS_SGL_SEGA_STM_H_ */
