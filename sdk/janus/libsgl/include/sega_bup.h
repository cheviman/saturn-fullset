/**
 *    Name:         sega_bup.h
 *    Description:  SGL's header of this name, the 2 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

#ifndef _JANUS_SGL_SEGA_BUP_H_
#define _JANUS_SGL_SEGA_BUP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct BupDate;

typedef struct BupDate BupDate;

struct BupDate {
	uint8_t year;
	uint8_t month;
	uint8_t day;
	uint8_t time;
	uint8_t min;
	uint8_t week;
};

#ifdef __cplusplus
}
#endif

#endif /* _JANUS_SGL_SEGA_BUP_H_ */
