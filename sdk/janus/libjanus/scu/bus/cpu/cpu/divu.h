/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_DIVU_H_
#define _JANUS_CPU_DIVU_H_

/// @file
/// @brief CPU Division Unit (DIVU): 64/32 and 32/32 division, fix16 division, status, and OVFI
/// interrupt.

#include <cpu/instructions.h>
#include <cpu/map.h>

#include <gamemath/fix16.h>

__BEGIN_DECLS

/// @defgroup CPU_DIVU CPU Division Unit (DIVU)
///
/// @details **Who may divide with it in an interrupt (#765).** Each CPU has one DIVU, and a division takes two
/// steps: a set (cpu_divu_64_32_set, cpu_divu_32_32_set, cpu_divu_fix16_set) and, some cycles later, a read
/// (cpu_divu_quotient_get, cpu_divu_remainder_get). A handler that divides between the two takes the registers, and
/// the program then reads the handler's quotient. The handler can't put the program's back: a write to DVDNTL or
/// DVDNT is what starts a division (SH7604 Hardware Manual, 10.3.1 and 10.3.2, p.292), so a quotient not yet read
/// only comes back by dividing again, which leaves that division's remainder in DVDNTH, and a division set up but
/// not yet started has no quotient to give back.
///
/// So on each CPU the DIVU is the program's: the code its main loop runs, and on the slave the entry
/// cpu_dual_slave_set gives it, polled or run from the FRT's input capture handler, which interrupts a loop that
/// never divides. An interrupt handler, Janus's callbacks included (scu_ic's, the timers', V-BLANK's and H-BLANK's,
/// cpu_dual_master_set's entry, cpu_divu_ovfi_set's handler), doesn't use it, directly or through the functions built
/// on it: fix16_div and fix16_t's operator/, fix16_tan, fix16_atan2, fix16_vec2_normalize, fix16_vec2_normalized,
/// fix16_vec3_normalize, fix16_vec3_normalized, fix16_vec3_normalize_start and _end, math3d_point_perspective_xform,
/// math3d_view_point_project, and libmic3d's point transforms and rendering. A handler divides with C's `/`, which
/// GCC compiles to libgcc's routines (DIV1 steps on the CPU, not the DIVU), and makes unit vectors with the
/// _table_newton2 functions, which divide with neither.
///
/// A program whose handlers must divide with the DIVU holds the interrupt mask over each of its own divisions, from
/// the set to the read. Janus's functions don't do it for every program: the mask costs 5 cycles a division (STC SR,
/// MOV, OR, LDC SR and LDC SR again, a cycle each: SH7604 Hardware Manual, tables 2.12, 2.14 and 2.17), it holds every
/// interrupt for the division's 39 cycles (10.3.1, p.292) and what runs beside them, and the split functions (this
/// header's set and read, fix16_vec3_normalize_start and _end) are there for the work a program does during those
/// cycles, which a mask would hold every interrupt across. sdk/tests/divu_handler runs both ways and the broken one.

/// @addtogroup CPU_DIVU
/// @{

/// @brief Callback type.
/// @see cpu_divu_ovfi_set
typedef void (*cpu_divu_ihr_t)(void);

/// @brief Determine if an overflow has occurred.
/// @returns `true` if an overflow has occurred. Otherwise, `false`.
///
/// ### Example
/// @code{.c}
/// cpu_divu_32_32_set(1000, 0);
/// if (cpu_divu_status_get()) {
/// 	// the division overflowed: its quotient means nothing
/// }
/// @endcode
static inline bool __always_inline
cpu_divu_status_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return ((cpu_ioregs->dvcr & 0x00000001) == 0x00000001);
}

/// @brief Obtain the quotient part at the end of a division operation.
/// @returns The quotient.
///
/// ### Example
/// @code{.c}
/// cpu_divu_32_32_set(1000, 7);
/// // the program's own work while the DIVU divides
/// uint32_t quotient = cpu_divu_quotient_get(); // 142
/// @endcode
static inline uint32_t __always_inline
cpu_divu_quotient_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return cpu_ioregs->dvdntl;
}

/// @brief Obtain the remainder part at the end of a division operation.
/// @returns The remainder.
///
/// ### Example
/// @code{.c}
/// cpu_divu_32_32_set(1000, 7);
/// // the program's own work while the DIVU divides
/// uint32_t remainder = cpu_divu_remainder_get(); // 6
/// @endcode
static inline uint32_t __always_inline
cpu_divu_remainder_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return cpu_ioregs->dvdnth;
}

/// @brief Perform a 64÷32 bit division operation.
///
/// @details The results are fetched using @ref cpu_divu_quotient_get.
///
/// @param dividendh The dividend's upper 32 bits.
/// @param dividendl The dividend's lower 32 bits: writing it starts the division.
/// @param divisor   The divisor.
///
/// ### Example
/// @code{.c}
/// uint32_t dh, dl;
/// cpu_divu_fix16_split(FIX16(3.5), &dh, &dl);
/// cpu_divu_64_32_set(dh, dl, FIX16(1.5));
/// // the program's own work while the DIVU divides
/// fix16_t quotient = (fix16_t)cpu_divu_quotient_get(); // 3.5 / 1.5 in fix16
/// @endcode
static inline void __always_inline
cpu_divu_64_32_set(uint32_t dividendh, uint32_t dividendl, uint32_t divisor)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->dvsr = divisor;
    cpu_ioregs->dvdnth = dividendh;
    /* Writing to CPU(DVDNTL) starts the operation */
    cpu_ioregs->dvdntl = dividendl;
}

/// @brief Perform a 32÷32 bit division operation.
///
/// @details The results are fetched using @ref cpu_divu_quotient_get.
///
/// @param dividend The dividend.
/// @param divisor  The divisor.
///
/// ### Example
/// @code{.c}
/// cpu_divu_32_32_set(100, 7);
/// // the program's own work while the DIVU divides
/// uint32_t quotient = cpu_divu_quotient_get(); // 14
/// @endcode
static inline void __always_inline
cpu_divu_32_32_set(uint32_t dividend, uint32_t divisor)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->dvsr = divisor;
    /* Writing to CPU(DVDNT) starts the operation */
    cpu_ioregs->dvdnt = dividend;
}

/// @brief Split a @ref fix16_t value into two 32-bit parts of the dividend.
///
/// @details Both @p dh and @p dl must not be `NULL`.
///
/// @param[in]  dividend The dividend to be split.
/// @param[out] dh       The dividend's upper 32 bits.
/// @param[out] dl       The dividend's lower 32 bits.
///
/// ### Example
/// @code{.c}
/// uint32_t dh, dl;
/// cpu_divu_fix16_split(FIX16(3.5), &dh, &dl); // the dividend's two words for cpu_divu_64_32_set
/// @endcode
static inline void __always_inline
cpu_divu_fix16_split(fix16_t dividend, uint32_t *dh, uint32_t *dl)
{
    *dh = cpu_instr_swapw((uint32_t)dividend);
    *dh = cpu_instr_extsw(*dh);
    *dl = (uint32_t)dividend << 16;
}

/// @brief Perform a fixed-point bit division operation.
///
/// @details The results are fetched using @ref cpu_divu_quotient_get. Cast to
/// @ref fix16_t.
///
/// @param dividend The dividend.
/// @param divisor  The divisor.
///
/// ### Example
/// @code{.c}
/// cpu_divu_fix16_set(FIX16(10.0), FIX16(3.0));
/// // the program's own work while the DIVU divides
/// fix16_t quotient = (fix16_t)cpu_divu_quotient_get();
/// @endcode
static inline void __always_inline
cpu_divu_fix16_set(fix16_t dividend, fix16_t divisor)
{
    uint32_t dh;
    uint32_t dl;

    cpu_divu_fix16_split(dividend, &dh, &dl);
    cpu_divu_64_32_set(dh, dl, (uint32_t)divisor);
}

/// @brief Obtain the interrupt priority level for CPU-DIVU.
/// @returns The interrupt priority level ranging from `0` to `15`.
///
/// ### Example
/// @code{.c}
/// uint8_t level = cpu_divu_interrupt_priority_get();
/// @endcode
static inline uint8_t __always_inline
cpu_divu_interrupt_priority_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return ((cpu_ioregs->ipra >> 12) & 0x0F);
}

/// @brief Set the interrupt priority level for CPU-DIVU.
///
/// @param priority The priority ranging from `0` to `15`.
///
/// ### Example
/// @code{.c}
/// cpu_divu_interrupt_priority_set(1);
/// @endcode
static inline void __always_inline
cpu_divu_interrupt_priority_set(uint8_t priority)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->ipra &= 0x0FFF;
    cpu_ioregs->ipra |= (priority & 0x0F) << 12;
}

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the interrupt handler for the CPU-DIVU OVFI interrupt.
/// @see cpu_divu_ovfi_set
#define cpu_divu_ovfi_clear() do {                                             \
    cpu_divu_ovfi_set(NULL);                                                   \
} while (false)

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the interrupt handler for the CPU-DIVU OVFI interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// It turns the interrupt on (DVCR's OVFIE) and leaves its level (IPRA bits 15-12) as it is: at 0, as a reset leaves
/// it, the handler never runs, so the program raises it (cpu_divu_interrupt_priority_set) above the mask of the code
/// that divides. With OVFIE on, taken or not, an overflowed quotient is the unit's intermediate result, where with it
/// off it is H'7FFFFFFF or H'80000000 (SH7604 hardware manual 10.3.3 and table 10.2, pp. 293-294).
///
/// @param ihr The interrupt handler.
///
/// @see cpu_divu_ovfi_clear
///
/// ### Example
/// @code{.c}
/// static void divu_overflow(void)
/// {
/// 	// a division overflowed
/// }
///
/// static void start(void)
/// {
/// 	cpu_divu_ovfi_set(divu_overflow);
/// }
/// @endcode
extern void cpu_divu_ovfi_set(cpu_divu_ihr_t ihr);

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_DIVU_H_ */
