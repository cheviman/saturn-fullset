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

/**
 * @file
 * @brief SGL's header of this name, the 2 names of it interface.json gives.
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

/** A date and time value, typedef'd from struct BupDate; libsgl's code doesn't use it. */
typedef struct BupDate BupDate;

/** A date and time made of six uint8_t fields: year, month, day, time, min and week. libsgl's code doesn't use it. */
struct BupDate {
	/** A member of BupDate of type uint8_t, named year; libsgl's code doesn't read it. */
	uint8_t year;
	/** A member of BupDate of type uint8_t, named month; libsgl's code doesn't read it. */
	uint8_t month;
	/** A member of BupDate of type uint8_t, named day; libsgl's code doesn't read it. */
	uint8_t day;
	/** A member of BupDate of type uint8_t, named time; libsgl's code doesn't read it. */
	uint8_t time;
	/** A member of BupDate of type uint8_t, named min; libsgl's code doesn't read it. */
	uint8_t min;
	/** A member of BupDate of type uint8_t, named week; libsgl's code doesn't read it. */
	uint8_t week;
};

#ifdef __cplusplus
}
#endif

#endif /* _JANUS_SGL_SEGA_BUP_H_ */
