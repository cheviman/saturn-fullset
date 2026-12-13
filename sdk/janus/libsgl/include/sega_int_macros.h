/**
 *    Name:         sega_int_macros.h
 *    Description:  The macros of sega_int.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sega_int.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SEGA_INT_MACROS_H_
#define _JANUS_SGL_SEGA_INT_MACROS_H_

/**
 * Enables and disables SCU interrupts by calling SYS_CHGSCUIM with the complement of enable bits as AND mask and
 * disable bits as OR mask.
 */
#define INT_ChgMsk(ena, dis) SYS_CHGSCUIM(~(ena), (dis))

#endif /* _JANUS_SGL_SEGA_INT_MACROS_H_ */
