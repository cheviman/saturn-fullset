/**
 *    Name:         sega_int.h
 *    Description:  SGL's header of this name, the 3 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_INT_H_
#define _JANUS_SGL_SEGA_INT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sega_sys.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The constants, with the value, size and signedness interface.json gives each. */
#define INT_MSK_DSP 32
#define INT_MSK_NULL 0

#ifdef __cplusplus
}
#endif

#include "sega_int_macros.h"

#endif /* _JANUS_SGL_SEGA_INT_H_ */
