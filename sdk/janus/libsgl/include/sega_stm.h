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

/**
 * @file
 * @brief SGL's header of this name, the 4 names of it interface.json gives.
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

/** A stream object, defined as a typedef of struct stmobj. */
typedef struct stmobj StmObj;

/** A handle to a stream object, defined as a pointer to StmObj. */
typedef StmObj *StmHn;

/** A callback type for stream transitions, taking a void pointer, a StmHn, and an int32_t, and returning an int32_t. */
typedef int32_t (*StmTrFunc)(void *, StmHn, int32_t);

/** The structure of a stream object, whose members the header gives below; libsgl's code doesn't use it. */
struct stmobj {
	/** A member of struct stmobj of type void *, named grp; libsgl's code doesn't read it. */
	void *grp;
	/** A member of struct stmobj of type struct stmobj *, named alias; libsgl's code doesn't read it. */
	struct stmobj *alias;
	/** A member of struct stmobj of type struct stmobj *, named sfadlst; libsgl's code doesn't read it. */
	struct stmobj *sfadlst;
	/** A member of struct stmobj of type struct stmobj *, named fltlst; libsgl's code doesn't read it. */
	struct stmobj *fltlst;
	/** A member of struct stmobj of type GfsHn, named gfs; libsgl's code doesn't read it. */
	GfsHn gfs;
	/** A pointer to a GfsFlow structure. */
	GfsFlow *flow;
	/**
	 * A member of struct stmobj holding a function pointer of the type StmTrFunc, named trfunc; libsgl's code
	 * doesn't read it.
	 */
	int32_t (*trfunc)(void *, struct stmobj *, int32_t);
	/** A member of struct stmobj of type void *, named obj; libsgl's code doesn't read it. */
	void *obj;
	/** A member of struct stmobj of type uint32_t *, named trsrc; libsgl's code doesn't read it. */
	uint32_t *trsrc;
	/** A member of struct stmobj of type int32_t, named adlt; libsgl's code doesn't read it. */
	int32_t adlt;
	/** A member of struct stmobj of type int32_t, named trfad; libsgl's code doesn't read it. */
	int32_t trfad;
	/** A member of struct stmobj of type uint8_t, named atr; libsgl's code doesn't read it. */
	uint8_t atr;
	/** A member of struct stmobj of type uint8_t, named svrstat; libsgl's code doesn't read it. */
	uint8_t svrstat;
};

#ifdef __cplusplus
}
#endif

#endif /* _JANUS_SGL_SEGA_STM_H_ */
