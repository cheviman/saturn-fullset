/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_BIOS_H_
#define _JANUS_BIOS_H_

/// @file
/// @brief Calls into the boot ROM for clock change, clock query, persistent memory access, and CD
/// player execution.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @brief The value 0, passed to bios_clock_speed_chg to select 26 MHz CPU clock.
#define CPU_CLOCK_SPEED_26MHZ 0
/// @brief The value 1, passed to bios_clock_speed_chg to select 28 MHz CPU clock.
#define CPU_CLOCK_SPEED_28MHZ 1

/// @brief Returns a pointer to the boot ROM's persistent memory area at 0x06000210.
/// @return Pointer to the persistent memory area.
///
/// ### Example
/// @code{.c}
/// uint8_t *mem = bios_power_persistent_memory_get();
/// (void)mem;
/// @endcode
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
 * and sets its entries again, as that clears them (#238). The log's rate
 * comes from the clock too (#1079): that function sets it again, this one
 * leaves it 6.6% off the one it had */
/// @brief Changes the CPU clock through the boot ROM's routine whose address is kept at 0x06000320.
/// @chip SMPC, through the boot ROM
/// @details Leaves the slave SH-2 off and the VDP1, VDP2, SCU and SCSP at their power-on values.
/// @param mode CPU_CLOCK_SPEED_26MHZ or CPU_CLOCK_SPEED_28MHZ.
///
/// ### Example
/// @code{.c}
/// bios_clock_speed_chg(CPU_CLOCK_SPEED_28MHZ);
/// @endcode
static inline void __always_inline
bios_clock_speed_chg(uint8_t mode)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x06000320;

    ((void (*)(uint8_t)) * bios_address)(mode);
}

/// @brief Reads the clock mode the boot ROM keeps at 0x06000324.
/// @return The mode last set, CPU_CLOCK_SPEED_26MHZ or CPU_CLOCK_SPEED_28MHZ.
///
/// ### Example
/// @code{.c}
/// uint32_t mode = bios_clock_speed_get();
/// (void)mode;
/// @endcode
static inline uint32_t __always_inline
bios_clock_speed_get(void)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x06000324;

    return *bios_address;
}

/// @brief Calls the boot ROM's CD player through the address kept at 0x0600026C; does not return.
///
/// The jump alone. A program leaves with cd_block_cd_player_exit(), which stops the slave and clears its notification
/// first.
///
/// ### Example
/// @code{.c}
/// bios_cd_player_execute();
/// @endcode
__noreturn static inline void __always_inline
bios_cd_player_execute(void)
{
    __register uint32_t *bios_address;
    bios_address = (uint32_t *)0x0600026C;

    ((void (*)(void)) * bios_address)();

    __builtin_unreachable();
}

/// @brief Jumps to the boot ROM's code at 0x00000420; does not return.
///
/// ### Example
/// @code{.c}
/// bios_execute();
/// @endcode
__noreturn static inline void __always_inline
bios_execute(void)
{
    ((void (*)(void))0x00000420)();

    __builtin_unreachable();
}

__END_DECLS

#endif /* !_JANUS_BIOS_H_ */
