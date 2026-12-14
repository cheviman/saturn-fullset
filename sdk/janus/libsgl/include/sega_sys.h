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

/**
 * @file
 * @brief SGL's header of this name, the 3 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SEGA_SYS_H_
#define _JANUS_SGL_SEGA_SYS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Declared under SGL's name in sega_sys.h (the system module), taking an int32_t. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 */
extern void SYS_CheckTrack(int32_t);
/**
 * Declared under SGL's name in sega_sys.h (the system module), taking an int32_t. libsgl has no body for it yet, so a
 * program that calls it doesn't link (libsgl's README, "Where it stands").
 */
extern void SYS_Exit(int32_t);

#ifdef __cplusplus
}
#endif

#include "sega_sys_macros.h"

#endif /* _JANUS_SGL_SEGA_SYS_H_ */
