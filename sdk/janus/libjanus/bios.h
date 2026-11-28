/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_BIOS_H_
#define _JANUS_BIOS_H_

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

#define CPU_CLOCK_SPEED_26MHZ 0
#define CPU_CLOCK_SPEED_28MHZ 1

static inline uint8_t *__always_inline
bios_power_persistent_memory_get(void)
{
    uint8_t *bios_address;
    bios_address = (uint8_t *)0x06000210;

    return bios_address;
}

/* The boot ROM's clock change routine, as it is: it leaves the slave SH-2 off
 * and the VDP1, VDP2, SCU and SCSP at their power-on values (SMPC User's
 * Manual ST-169-R1, CKCHG352 p.30, CKCHG320 p.31). vdp2_tvmd_display_res_set
 * calls it and then starts the slave again as cpu_dual had it; a program
 * that calls it itself starts the slave again with cpu_dual_comm_mode_set
 * and sets its entries again, as that clears them (#238) */
static inline void __always_inline
bios_clock_speed_chg(uint8_t mode)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x06000320;

    ((void (*)(uint8_t)) * bios_address)(mode);
}

static inline uint32_t __always_inline
bios_clock_speed_get(void)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x06000324;

    return *bios_address;
}

static inline void __noreturn __always_inline
bios_cd_player_execute(void)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x0600026C;

    ((void (*)(void)) * bios_address)();

    __builtin_unreachable();
}

static inline void __noreturn __always_inline
bios_execute(void)
{
    ((void (*)(void))0x00000420)();

    __builtin_unreachable();
}

__END_DECLS

#endif /* !_JANUS_BIOS_H_ */
