/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_FRT_H_
#define _JANUS_CPU_FRT_H_

/// @file
/// @brief The CPU free-running timer (FRT): divisors, 1ms tick counts, registers and IRQ handlers.

#include <stdbool.h>

#include <sys/cdefs.h>

#include <cpu/map.h>
#include <cpu/registers.h>

__BEGIN_DECLS

/// @defgroup CPU_FRT CPU Free-Running Timer (FRT)

/// @addtogroup CPU_FRT
/// @{

/// @deprecated To be removed and replaced as an `enum`.
#define CPU_FRT_CLOCK_DIV_8             0x00
/// @deprecated To be removed and replaced as an `enum`.
#define CPU_FRT_CLOCK_DIV_32            0x01
/// @deprecated To be removed and replaced as an `enum`.
#define CPU_FRT_CLOCK_DIV_128           0x02
/// @brief Clock divisor value 0x03 for TCR: the FRT counts on the rising edge of an external clock.
#define CPU_FRT_CLOCK_DIV_RISING_EDGE   0x03

/// The clock phi the SH-2s and their FRT run at, in Hz: the SMPC's PLL, by the TV standard and the
/// horizontal resolution's mode (ST-169-R1 p.3, table 1.1, "DOT SEL OFF Status": 26.8741 MHz NTSC and
/// 26.6875 MHz PAL in 320 mode, 28.6364 MHz and 28.4375 MHz in 352 mode). The manual gives four
/// decimals, so these are exact to 100 Hz and no more.
#define CPU_CLOCK_NTSC_320_HZ           26874100UL
/// @brief The CPU clock in Hz for NTSC in 352-mode horizontal resolution: 28.6364 MHz.
#define CPU_CLOCK_NTSC_352_HZ           28636400UL
/// @brief The CPU clock in Hz for PAL in 320-mode horizontal resolution: 26.6875 MHz.
#define CPU_CLOCK_PAL_320_HZ            26687500UL
/// @brief The CPU clock in Hz for PAL in 352-mode horizontal resolution: 28.4375 MHz.
#define CPU_CLOCK_PAL_352_HZ            28437500UL

/// FRT ticks in 1 ms at clock @p hz counting phi/@p div, rounded to the nearest.
#define CPU_FRT_COUNT_1MS(hz, div)      (((hz) + (div) * 500UL) / ((div) * 1000UL))

// libyaul had these twelve as literals. The nine of NTSC and of PAL 320 mode are the manual's clocks
// rounded (0x0D1F, 0x0348, 0x00D2; 0x0DFC, 0x037F, 0x00E0; 0x0D08, 0x0342, 0x00D0); the three of PAL
// 352 mode were NTSC 352 mode's, 0.7% fast for 28.4375 MHz, and are now 0x0DE3, 0x0379 and 0x00DE (#114).

/// Tick count value representing 1ms for a NTSC machine in 320-mode with a
/// @f$\frac{\phi}{8}@f$ clock divisor.
#define CPU_FRT_NTSC_320_8_COUNT_1MS    CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_320_HZ, 8)
/// Tick count value representing 1ms for a NTSC machine in 320-mode with a
/// @f$\frac{\phi}{32}@f$ clock divisor.
#define CPU_FRT_NTSC_320_32_COUNT_1MS   CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_320_HZ, 32)
/// Tick count value representing 1ms for a NTSC machine in 320-mode with a
/// @f$\frac{\phi}{128}@f$ clock divisor.
#define CPU_FRT_NTSC_320_128_COUNT_1MS  CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_320_HZ, 128)

/// Tick count value representing 1ms for a NTSC machine in 352-mode with a
/// @f$\frac{\phi}{8}@f$ clock divisor.
#define CPU_FRT_NTSC_352_8_COUNT_1MS    CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_352_HZ, 8)
/// Tick count value representing 1ms for a NTSC machine in 352-mode with a
/// @f$\frac{\phi}{32}@f$ clock divisor.
#define CPU_FRT_NTSC_352_32_COUNT_1MS   CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_352_HZ, 32)
/// Tick count value representing 1ms for a NTSC machine in 352-mode with a
/// @f$\frac{\phi}{128}@f$ clock divisor.
#define CPU_FRT_NTSC_352_128_COUNT_1MS  CPU_FRT_COUNT_1MS(CPU_CLOCK_NTSC_352_HZ, 128)

/// Tick count value representing 1ms for a PAL machine in 320-mode with a
/// @f$\frac{\phi}{8}@f$ clock divisor.
#define CPU_FRT_PAL_320_8_COUNT_1MS     CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_320_HZ, 8)
/// Tick count value representing 1ms for a PAL machine in 320-mode with a
/// @f$\frac{\phi}{32}@f$ clock divisor.
#define CPU_FRT_PAL_320_32_COUNT_1MS    CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_320_HZ, 32)
/// Tick count value representing 1ms for a PAL machine in 320-mode with a
/// @f$\frac{\phi}{128}@f$ clock divisor.
#define CPU_FRT_PAL_320_128_COUNT_1MS   CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_320_HZ, 128)

/// Tick count value representing 1ms for a PAL machine in 352-mode with a
/// @f$\frac{\phi}{8}@f$ clock divisor.
#define CPU_FRT_PAL_352_8_COUNT_1MS     CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_352_HZ, 8)
/// Tick count value representing 1ms for a PAL machine in 352-mode with a
/// @f$\frac{\phi}{32}@f$ clock divisor.
#define CPU_FRT_PAL_352_32_COUNT_1MS    CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_352_HZ, 32)
/// Tick count value representing 1ms for a PAL machine in 352-mode with a
/// @f$\frac{\phi}{128}@f$ clock divisor.
#define CPU_FRT_PAL_352_128_COUNT_1MS   CPU_FRT_COUNT_1MS(CPU_CLOCK_PAL_352_HZ, 128)

/// @brief Callback type.
/// @see cpu_frt_oca_set
/// @see cpu_frt_ocb_set
/// @see cpu_frt_ovi_set
typedef void (*cpu_frt_ihr_t)(void);

/// @cond
// FRC, OCRA, OCRB and ICR are 16-bit registers on an 8-bit bus: FRC and ICR are read, and FRC, OCRA and OCRB
// written, as two bytes through the one TEMP register they share (SH7604 hardware manual, 11.3, p. 304). A handler
// that reads FRC between the two bytes leaves its own byte in TEMP, so every such access of Janus's is made with the
// interrupts masked (#837). The NMI can't be masked: a handler of it that reads FRC can still break one.
static inline uint32_t __always_inline
__cpu_frt_temp_lock(void)
{
    const uint32_t reg_sr = cpu_reg_sr_get();

    cpu_reg_sr_set(reg_sr | CPU_SR_I_BITS_MASK);

    return reg_sr & CPU_SR_I_BITS_MASK;
}

// SR as it is now, so that T and the rest are kept, with the mask the lock found.
static inline void __always_inline
__cpu_frt_temp_unlock(uint32_t i_bits)
{
    cpu_reg_sr_set((cpu_reg_sr_get() & ~CPU_SR_I_BITS_MASK) | i_bits);
}
/// @endcond

/// @brief Set the 2-byte FRT tick count.
///
/// @details Masks interrupts around the two byte writes, which go through TEMP.
///
/// @param count The 2-byte tick value to set.
///
/// ### Example
/// @code{.c}
/// cpu_frt_count_set(0); // the count from 0, as a measure starts
/// @endcode
static inline void __always_inline
cpu_frt_count_set(uint16_t count)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t i_bits = __cpu_frt_temp_lock();

    cpu_ioregs->frch = (uint8_t)(count >> 8);
    cpu_ioregs->frcl = (uint8_t)(count & 0xFF);

    __cpu_frt_temp_unlock(i_bits);
}

/// @brief Obtain the current 2-byte FRT tick count.
///
/// @details Masks interrupts around the two byte reads, which go through TEMP, so that a handler may read the count
/// too.
///
/// @returns Return the 2-byte FRT tick count.
///
/// ### Example
/// @code{.c}
/// uint16_t ticks = cpu_frt_count_get();
/// @endcode
static inline uint16_t __always_inline
cpu_frt_count_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t i_bits = __cpu_frt_temp_lock();

    const uint16_t reg_frth = cpu_ioregs->frch;
    const uint16_t reg_frtl = cpu_ioregs->frcl;

    __cpu_frt_temp_unlock(i_bits);

    return (reg_frth << 8) | reg_frtl;
}

/// @brief Obtain the ICR value.
///
/// @details On detecting an edge (rising or falling) of the input capture
/// signal, the FRT tick count at that instant is loaded into the ICR.
///
/// @returns The ICR value.
///
/// ### Example
/// @code{.c}
/// uint16_t captured = cpu_frt_input_capture_get();
/// @endcode
static inline uint16_t __always_inline
cpu_frt_input_capture_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t i_bits = __cpu_frt_temp_lock();

    const uint8_t reg_ficrh = cpu_ioregs->ficrh;
    const uint8_t reg_ficrl = cpu_ioregs->ficrl;

    __cpu_frt_temp_unlock(i_bits);

    return (reg_ficrh << 8) | reg_ficrl;
}

/// @brief Obtain the interrupt priority level for CPU-FRT.
/// @returns The interrupt priority level ranging from `0` to `15`.
///
/// ### Example
/// @code{.c}
/// uint8_t priority = cpu_frt_interrupt_priority_get();
/// @endcode
static inline uint8_t __always_inline
cpu_frt_interrupt_priority_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return ((cpu_ioregs->iprb >> 8) & 0x0F);
}

/// @brief Set the interrupt priority level for CPU-FRT.
///
/// @param priority The priority ranging from `0` to `15`.
///
/// ### Example
/// @code{.c}
/// cpu_frt_interrupt_priority_set(1);
/// @endcode
static inline void __always_inline
cpu_frt_interrupt_priority_set(uint8_t priority)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* Set the interrupt priority level for FRT (shared amongst all FRT
     * related interrupts */
    cpu_ioregs->iprb &= 0xF0FF;
    cpu_ioregs->iprb |= (priority & 0x0F) << 8;
}

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the interrupt handler for the CPU-FRT OCA interrupt.
///
/// @see cpu_frt_oca_set
#define cpu_frt_oca_clear() do {                                               \
    cpu_frt_oca_set(0, NULL);                                                  \
} while (false)

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the interrupt handler for the CPU-FRT OCB interrupt.
///
/// @see cpu_frt_ocb_set
#define cpu_frt_ocb_clear() do {                                               \
    cpu_frt_ocb_set(0, NULL);                                                  \
} while (false)

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the interrupt handler for the CPU-FRT OVI interrupt.
///
/// @see cpu_frt_ovi_set
#define cpu_frt_ovi_clear() do {                                               \
    cpu_frt_ovi_set(NULL);                                                     \
} while (false)

/// @brief The clock this CPU's FRT counts, TCR's CKS1-0 (SH7604 11.2.5, p. 302).
///
/// @details A time kept in ticks of phi/8 is `ticks >> (2 * cpu_frt_clock_div_get())` at any of the three divisors of
/// phi (#1055).
///
/// @returns `CPU_FRT_CLOCK_DIV_8`, `_32` or `_128`, or `CPU_FRT_CLOCK_DIV_RISING_EDGE`.
///
/// ### Example
/// @code{.c}
/// if (cpu_frt_clock_div_get() != CPU_FRT_CLOCK_DIV_8)
///     cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
/// @endcode
static inline uint8_t __always_inline
cpu_frt_clock_div_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    return cpu_ioregs->tcr & 0x03;
}

/// @brief Fully initialize the CPU-FRT depending with a specific clock divisor.
///
/// @details This function is heavy handed in that it resets the interrupt
/// priority levels for all FRT related interrupts, clears the interrupt
/// handlers, and resets the FRT count.
///
/// This function will properly initialize the CPU-FRT on either the master or
/// slave CPU.
///
/// @param clock_div The clock divisor.
///
/// ### Example
/// @code{.c}
/// cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
/// @endcode
extern void cpu_frt_init(uint8_t clock_div);

/// @brief Obtain the FRT tick count that makes 1ms now.
///
/// @details The count depends on the clock divisor set in TCR, on the CPU
/// clock (26 or 28 MHz, which the horizontal resolution picks) and on the
/// console's TV standard: the caller asks for a millisecond, never for its
/// region (#37). The counts are the `CPU_FRT_*_COUNT_1MS` values.
///
/// @returns The tick count of 1ms, or `0` when the FRT counts an external
/// clock (`CPU_FRT_CLOCK_DIV_RISING_EDGE`), which has no millisecond.
///
/// ### Example
/// @code{.c}
/// uint16_t ms = cpu_frt_count_1ms_get(); // the counts in 1 ms, by cpu_frt_init's divisor
/// @endcode
extern uint16_t cpu_frt_count_1ms_get(void);

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the interrupt handler for the CPU-FRT OCA interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// Masks interrupts from TOCR's OCRS select to the compare register's write, which share one address with the other
/// compare's (#854), so that a handler may call cpu_frt_ocb_set() meanwhile.
///
/// @param count The tick count to trigger OCA on.
/// @param ihr   The interrupt handler.
///
/// @see cpu_frt_oca_clear
///
/// ### Example
/// @code{.c}
/// static void tick(void)
/// {
/// 	// every time the FRT reaches compare A
/// }
///
/// static void start(void)
/// {
/// 	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
/// 	cpu_frt_oca_set(cpu_frt_count_1ms_get(), tick);
/// }
/// @endcode
extern void cpu_frt_oca_set(uint16_t count, cpu_frt_ihr_t ihr);

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the interrupt handler for the CPU-FRT OCB interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// Masks interrupts from TOCR's OCRS select to the compare register's write, which share one address with the other
/// compare's (#854), so that a handler may call cpu_frt_oca_set() meanwhile.
///
/// @param count The tick count to trigger OCB on.
/// @param ihr   The interrupt handler.
///
/// @see cpu_frt_ocb_clear
///
/// ### Example
/// @code{.c}
/// static void on_compare_b(void)
/// {
/// 	// Handle the OCB match.
/// }
///
/// static void start(void)
/// {
/// 	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
/// 	cpu_frt_ocb_set(2000, on_compare_b);
/// }
/// @endcode
extern void cpu_frt_ocb_set(uint16_t count, cpu_frt_ihr_t ihr);

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the interrupt handler for the CPU-FRT OVI interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// @param ihr The interrupt handler.
///
/// @see cpu_frt_ovi_clear
///
/// ### Example
/// @code{.c}
/// static void on_overflow(void)
/// {
/// 	// Handle the FRT overflow.
/// }
///
/// static void start(void)
/// {
/// 	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
/// 	cpu_frt_ovi_set(on_overflow);
/// }
/// @endcode
extern void cpu_frt_ovi_set(cpu_frt_ihr_t ihr);

/// @ingroup CPU_INTC_HELPERS
/// @brief The handler cpu_frt_ovi_set gave this CPU's OVI interrupt, or `NULL` when it has none or the interrupt is
/// off (TIER's OVIE at 0, SH7604 hardware manual 11.2.4, p. 300), as cpu_frt_init leaves it (#390).
/// @return The handler cpu_frt_ovi_set set, or NULL when the interrupt is off or the handler is the
/// BIOS default.
///
/// ### Example
/// @code{.c}
/// cpu_frt_ihr_t handler = cpu_frt_ovi_get();
/// if (handler == NULL) {
/// 	// No OVI handler is installed, the interrupt is off, or it is the BIOS default.
/// }
/// @endcode
extern cpu_frt_ihr_t cpu_frt_ovi_get(void);

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_FRT_H_ */
