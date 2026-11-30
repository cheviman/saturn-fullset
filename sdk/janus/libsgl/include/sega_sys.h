/**
 *    Name:         sega_sys.h
 *    Description:  SGL's header of this name, the 3 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_SYS_H_
#define _JANUS_SGL_SEGA_SYS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void SYS_CheckTrack(int32_t);
extern void SYS_Exit(int32_t);

#ifdef __cplusplus
}
#endif

#include "sega_sys_macros.h"

#endif /* _JANUS_SGL_SEGA_SYS_H_ */
