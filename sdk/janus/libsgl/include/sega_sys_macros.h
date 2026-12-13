/**
 *    Name:         sega_sys_macros.h
 *    Description:  The macros of sega_sys.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sega_sys.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SEGA_SYS_MACROS_H_
#define _JANUS_SGL_SEGA_SYS_MACROS_H_

/** Where the BIOS keeps the address of its SCU interrupt mask function: 0x06000344, interface.json's sentence. */
#define SYS_BIOS_CHGSCUIM_VECTOR ((uint32_t *)0x06000344)

/** Changes the SCU interrupt mask through the BIOS: its function, whose address SYS_BIOS_CHGSCUIM_VECTOR
 * holds, with an AND mask and an OR mask. //? The function's parameter types are not stated: uint32_t. */
#define SYS_CHGSCUIM(and_mask, or_mask) \
	((**(void (**)(uint32_t, uint32_t))SYS_BIOS_CHGSCUIM_VECTOR)((and_mask), (or_mask)))

#endif /* _JANUS_SGL_SEGA_SYS_MACROS_H_ */
