/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_REGISTERS_H_
#define _JANUS_CPU_REGISTERS_H_

/// @file
/// @brief CPU register access for the SH-2: bit masks for `sr`, a register-state struct, and inline
/// get/set helpers.

#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup CPU_REGISTERS CPU Registers

/// @addtogroup CPU_REGISTERS
/// @{

/// @brief CPU `sr` register `T` bit that indicates carry/borrow or overflow/underflow.
#define CPU_SR_T_BIT_MASK       0x00000001
/// @brief CPU `sr` register `S` bit is used by the multiply/accumulate instructions.
#define CPU_SR_S_BIT_MASK       0x00000002
/// @brief CPU `sr` register `I` bits are used for the interrupt mask bits.
#define CPU_SR_I_BITS_MASK      0x000000F0
/// @brief CPU `sr` register `Q` bit used by `div0u`, `divu0s`, and `div1` instructions.
#define CPU_SR_Q_BIT_MASK       0x00000100
/// @brief CPU `sr` register `M` bit used by `divu0`, `divu0s`, and `div1` instructions.
#define CPU_SR_M_BIT_MASK       0x00000200

/// @brief Represent the register configuration.
typedef struct cpu_registers {
        /// `sp` register (or `r15`).
        uint32_t sp;
        /// Registers `r0`..`r14`.
        uint32_t r[15];
        /// `macl` register.
        uint32_t macl;
        /// `mach` register.
        uint32_t mach;
        /// `vbr` register.
        uint32_t vbr;
        /// `gbr` register.
        uint32_t gbr;
        /// `pr` register.
        uint32_t pr;
        /// `pc` register.
        uint32_t pc;
        /// `sr` register.
        uint32_t sr;
} __packed __aligned(4) cpu_registers_t;

/// @brief Set the `gbr` register.
///
/// The appropriate `gbr` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @warning Janus may use this register at some point in the future.
///
/// @param reg_gbr The 32-bit value.
///
/// ### Example
/// @code{.c}
/// extern uint8_t globals[]; // the program's table that GBR-relative accesses read
/// cpu_reg_gbr_set((uint32_t)(uintptr_t)globals);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_gbr_set(uint32_t reg_gbr)
{
        __declare_asm("ldc %0, gbr"
            : /* No outputs */
            : "r" (reg_gbr));
}
__END_ASM

/// @brief Obtain the 32-bit value of the `gbr` register.
///
/// @details The appropriate `gbr` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `gbr` register.
///
/// ### Example
/// @code{.c}
/// uint32_t base = cpu_reg_gbr_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_gbr_get(void)
{
        __register uint32_t reg_gbr;

        __declare_asm("stc gbr, %0"
            : "=r" (reg_gbr)
            : /* No inputs */
        );

        return reg_gbr;
}
__END_ASM

/// @brief Set the `vbr` register.
///
/// @details The `vbr` register defaults to `0x0600000` for the master CPU, and
/// `0x06000400` for the slave CPU.
///
/// The appropriate `vbr` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @param reg_vbr The 32-bit value.
///
/// @details A compiler barrier: from this instruction on, an exception or interrupt reads its vector at VBR plus
/// the vector number times 4 (SH7604 hardware manual 4.1.3, table 4.3, p. 69), so a table the program has just
/// written has to be in memory by then. Without the "memory" clobber GCC may move the table's stores past the
/// `ldc` (#414). The SH-2 itself needs nothing more: it executes in order.
///
/// ### Example
/// @code{.c}
/// extern void *vector_table[256]; // the program's own vectors, every handler in it
/// cpu_reg_vbr_set((uint32_t)(uintptr_t)vector_table);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_vbr_set(uint32_t reg_vbr)
{
        __declare_asm("ldc %0, vbr"
            : /* No outputs */
            : "r" (reg_vbr)
            : "memory");
}
__END_ASM

/// @brief Obtain the 32-bit value of the `vbr` register.
///
/// @details The appropriate `vbr` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `vbr` register.
///
/// ### Example
/// @code{.c}
/// uint32_t vbr = cpu_reg_vbr_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_vbr_get(void)
{
        __register uint32_t reg_vbr;

        __declare_asm("stc vbr, %0"
            : "=r" (reg_vbr)
            : /* No inputs */
        );

        return reg_vbr;
}
__END_ASM

/// @brief Set the `mach` register.
///
/// The appropriate `mach` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @param reg_mach The 32-bit value.
///
/// ### Example
/// @code{.c}
/// const uint32_t high = cpu_reg_mach_get(); // kept across the program's own multiply
/// cpu_reg_mach_set(high);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_mach_set(uint32_t reg_mach)
{
        __declare_asm("lds %0, mach"
            : /* No outputs */
            : "r" (reg_mach));
}
__END_ASM

/// @brief Obtain the 32-bit value of the `mach` register.
///
/// @details The appropriate `mach` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `mach` register.
///
/// ### Example
/// @code{.c}
/// uint32_t high = cpu_reg_mach_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_mach_get(void)
{
        __register uint32_t reg_mach;

        __declare_asm("sts mach, %0"
            : "=r" (reg_mach)
            : /* No inputs */
        );

        return reg_mach;
}
__END_ASM

/// @brief Set the `macl` register.
///
/// The appropriate `macl` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @param reg_macl The 32-bit value.
///
/// ### Example
/// @code{.c}
/// cpu_reg_mach_set(0);
/// cpu_reg_macl_set(0); // MAC cleared, as cpu_instr_clrmac does
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_macl_set(uint32_t reg_macl)
{
        __declare_asm("lds %0, macl"
            : /* No outputs */
            : "r" (reg_macl));
}
__END_ASM

/// @brief Obtain the 32-bit value of the `macl` register.
///
/// @details The appropriate `macl` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `macl` register.
///
/// ### Example
/// @code{.c}
/// uint32_t macl = cpu_reg_macl_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_macl_get(void)
{
        __register uint32_t reg_macl;

        __declare_asm("sts macl, %0"
            : "=r" (reg_macl)
            : /* No inputs */
        );

        return reg_macl;
}
__END_ASM

/// @brief Set the `pr` register
///
/// The appropriate `pr` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @param reg_pr The 32-bit value.
///
/// ### Example
/// @code{.c}
/// // only where nothing returns with the PR the compiler kept: the next rts goes to resume
/// extern void resume(void);
/// cpu_reg_pr_set((uint32_t)(uintptr_t)resume);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_pr_set(uint32_t reg_pr)
{
        __declare_asm("lds %0, pr"
            : /* No outputs */
            : "r" (reg_pr));
}
__END_ASM

/// @brief Obtain the 32-bit value of the `pr` register.
///
/// @details The appropriate `pr` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `pr` register.
///
/// ### Example
/// @code{.c}
/// uint32_t pr = cpu_reg_pr_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_pr_get(void)
{
        __register uint32_t reg_pr;

        __declare_asm("sts pr, %0"
            : "=r" (reg_pr)
            : /* No inputs */
        );

        return reg_pr;
}
__END_ASM

/// @brief Set the `sr` register
///
/// The appropriate `sr` value will be set depending on which CPU you're
/// executing this inlined function on.
///
/// @param reg_sr The 32-bit value.
///
/// @details A compiler barrier: setting the interrupt mask (cpu_intc_mask_set) opens and closes the critical
/// sections around what an interrupt handler shares, and without the "memory" clobber GCC may move an ordinary
/// load or store across the `ldc`, out of the section, or keep a value from before it (#358). With LTO it sees
/// across files too. The SH-2 itself needs nothing more: it executes in order, and LDC only delays the
/// acceptance of an interrupt by one instruction (SH7604 hardware manual, 4.6.2 and table 4.10, p. 75).
///
/// ### Example
/// @code{.c}
/// uint32_t sr = cpu_reg_sr_get();
/// cpu_reg_sr_set(sr & ~CPU_SR_I_BITS_MASK);
/// @endcode
__BEGIN_ASM
static inline void __always_inline
cpu_reg_sr_set(uint32_t reg_sr)
{
        __declare_asm("ldc %0, sr"
            : /* No outputs */
            : "r" (reg_sr)
            : "memory");
}
__END_ASM

/// @brief Obtain the 32-bit value of the `sr` register.
///
/// @details The appropriate `sr` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `sr` register.
///
/// ### Example
/// @code{.c}
/// uint32_t mask = cpu_reg_sr_get() & CPU_SR_I_BITS_MASK; // the interrupt mask, I3-I0
/// @endcode
static inline uint32_t __always_inline
__BEGIN_ASM
cpu_reg_sr_get(void)
{
        __register uint32_t reg_sr;

        __declare_asm("stc sr, %0"
            : "=r" (reg_sr)
            : /* No inputs */
        );

        return reg_sr;
}
__END_ASM

/// @brief Obtain the 32-bit value of the `fp` (or `r14`) register.
///
/// @details The appropriate `fp` (or `r14`) value will be returned depending on
/// which CPU you're executing this inlined function on.
///
/// @note Janus passes `-fomit-frame-pointer` to GCC, so the the frame pointer is
/// not being tracked.
///
/// @returns The 32-bit value of the `fp` (or `r14`) register.
///
/// ### Example
/// @code{.c}
/// uint32_t fp = cpu_reg_fp_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_fp_get(void)
{
        __register uint32_t reg_r14;

        __declare_asm("mov r14, %0"
            : "=r" (reg_r14)
            : /* No inputs */
        );

        return reg_r14;
}
__END_ASM

/// @brief Obtain the 32-bit value of the `sp` register.
///
/// @details The appropriate `sp` value will be returned depending on which CPU
/// you're executing this inlined function on.
///
/// @returns The 32-bit value of the `sp` register.
///
/// ### Example
/// @code{.c}
/// uint32_t sp = cpu_reg_sp_get();
/// @endcode
__BEGIN_ASM
static inline uint32_t __always_inline
cpu_reg_sp_get(void)
{
        __register uint32_t reg_r15;

        __declare_asm("mov r15, %0"
            : "=r" (reg_r15)
            : /* No inputs */
        );

        return reg_r15;
}
__END_ASM

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_REGISTERS_H_ */
