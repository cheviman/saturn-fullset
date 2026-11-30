/**
 *    Name:         sega_snd.h
 *    Description:  SGL's header of this name, the 24 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_SND_H_
#define _JANUS_SGL_SEGA_SND_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
#define SND_KD_DSP_PRG 2

typedef uint8_t SndAreaMap;

typedef uint16_t SndCdVlAnl;

typedef struct {
	SndCdVlAnl left;
	SndCdVlAnl right;
} SndCdHzVl;

typedef struct {
	SndCdHzVl high;
	SndCdHzVl mid;
	SndCdHzVl low;
} SndCdHzSrVl;

typedef uint8_t SndEfctBnkNum;

typedef struct {
	uint16_t *prg_adr;
	uint16_t prg_sz;
	uint16_t *ara_adr;
	uint16_t ara_sz;
} SndIniDt;

typedef uint8_t SndLev;

typedef int8_t SndPan;

typedef uint8_t SndRet;

extern SndRet SND_ChgEfct(SndEfctBnkNum);
extern SndRet SND_ChgMap(SndAreaMap);
extern void SND_GetAnlHzVl(SndCdHzSrVl *);
extern void SND_GetAnlTlVl(SndCdVlAnl *, SndCdVlAnl *);
extern void SND_Init(SndIniDt *);
extern void SND_MoveData(uint16_t *, uint32_t, uint16_t, uint16_t);
extern SndRet SND_SetCdDaLev(SndLev, SndLev);
extern SndRet SND_SetCdDaPan(SndPan, SndPan);
extern SndRet SND_StartVlAnl(void);
extern SndRet SND_StopVlAnl(void);

#ifdef __cplusplus
}
#endif

#include "sega_snd_macros.h"

#endif /* _JANUS_SGL_SEGA_SND_H_ */
