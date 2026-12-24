/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_SCU_IC_H_
#define _JANUS_SCU_IC_H_

/// @file
/// @brief SCU interrupt controller: interrupt vectors, IMS and IST registers, handler
/// registration, and the priority table.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>

#include <scu/map.h>

__BEGIN_DECLS

/// @defgroup SCU_IC SCU IC
/// The SCU's interrupt controller: its vectors, the mask (IMS) and status (IST)
/// registers, and the handlers.

/// @defgroup SCU_IC_HELPERS SCU IC Setters
/// These functions set the interrupt handler for their respective SCU IC
/// interrupt.

/// @addtogroup SCU_IC
/// @{

/// @brief Interrupt vectors.
typedef enum scu_ic_interrupt {
    /// VBLANK-IN interrupt.
    SCU_IC_INTERRUPT_VBLANK_IN       = 0x40,
    /// VBLANK-OUT interrupt.
    SCU_IC_INTERRUPT_VBLANK_OUT      = 0x41,
    /// HBLANK-IN interrupt.
    SCU_IC_INTERRUPT_HBLANK_IN       = 0x42,
    /// SCU timer #0 interrupt.
    SCU_IC_INTERRUPT_TIMER_0         = 0x43,
    /// SCU timer #1 interrupt.
    SCU_IC_INTERRUPT_TIMER_1         = 0x44,
    /// SCU-DSP Program end interrupt.
    SCU_IC_INTERRUPT_DSP_END         = 0x45,
    /// Sound request interrupt.
    SCU_IC_INTERRUPT_SOUND_REQUEST   = 0x46,
    /// SMPC System manager interrupt.
    SCU_IC_INTERRUPT_SYSTEM_MANAGER  = 0x47,
    /// SMPC Pad interrupt.
    SCU_IC_INTERRUPT_PAD_INTERRUPT   = 0x48,
    /// SCU-DMA level 2 end interrupt.
    SCU_IC_INTERRUPT_LEVEL_2_DMA_END = 0x49,
    /// SCU-DMA level 1 end interrupt.
    SCU_IC_INTERRUPT_LEVEL_1_DMA_END = 0x4A,
    /// SCU-DMA level 0 end interrupt.
    SCU_IC_INTERRUPT_LEVEL_0_DMA_END = 0x4B,
    /// SCU-DMA illegal interrupt.
    SCU_IC_INTERRUPT_DMA_ILLEGAL     = 0x4C,
    /// VDP1 sprite end interrupt.
    SCU_IC_INTERRUPT_SPRITE_END      = 0x4D,
    // The A-Bus's external interrupts, a cartridge's or the CD block's (external 00), as SCU User's Manual Table 2.1
    // (p.27) names them, with their levels: 50H-53H 7, 54H-57H 4, 58H-5FH 1. IMS bit 15 (SCU_IC_MASK_A_BUS) masks all
    // sixteen (Figure 3.21, p.57); IST's bits 16-31 are theirs, SCU_IC_IST_EXTERNAL_00 to _15 (#434). Once one is
    // taken, the A-Bus's interrupts stay without effect until the program writes 1 to AIACK (3.6, p.61). 4EH and 4FH
    // are no interrupt of the SCU: Table 2.1's bits 14 and 15 have no factor.
    /// A-Bus external interrupt 00, level 7.
    SCU_IC_INTERRUPT_EXTERNAL_00     = 0x50,
    /// A-Bus external interrupt 01, level 7.
    SCU_IC_INTERRUPT_EXTERNAL_01     = 0x51,
    /// A-Bus external interrupt 02, level 7.
    SCU_IC_INTERRUPT_EXTERNAL_02     = 0x52,
    /// A-Bus external interrupt 03, level 7.
    SCU_IC_INTERRUPT_EXTERNAL_03     = 0x53,
    /// A-Bus external interrupt 04, level 4.
    SCU_IC_INTERRUPT_EXTERNAL_04     = 0x54,
    /// A-Bus external interrupt 05, level 4.
    SCU_IC_INTERRUPT_EXTERNAL_05     = 0x55,
    /// A-Bus external interrupt 06, level 4.
    SCU_IC_INTERRUPT_EXTERNAL_06     = 0x56,
    /// A-Bus external interrupt 07, level 4.
    SCU_IC_INTERRUPT_EXTERNAL_07     = 0x57,
    /// A-Bus external interrupt 08, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_08     = 0x58,
    /// A-Bus external interrupt 09, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_09     = 0x59,
    /// A-Bus external interrupt 10, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_10     = 0x5A,
    /// A-Bus external interrupt 11, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_11     = 0x5B,
    /// A-Bus external interrupt 12, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_12     = 0x5C,
    /// A-Bus external interrupt 13, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_13     = 0x5D,
    /// A-Bus external interrupt 14, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_14     = 0x5E,
    /// A-Bus external interrupt 15, level 1.
    SCU_IC_INTERRUPT_EXTERNAL_15     = 0x5F
} scu_ic_interrupt_t;

/// @brief Mask values.
typedef enum scu_ic_mask {
    /// Value of `0`.
    SCU_IC_MASK_NONE            = 0x00000000,
    /// VBLANK-IN mask.
    SCU_IC_MASK_VBLANK_IN       = 0x00000001,
    /// VBLANK-OUT mask.
    SCU_IC_MASK_VBLANK_OUT      = 0x00000002,
    /// HBLANK-IN mask.
    SCU_IC_MASK_HBLANK_IN       = 0x00000004,
    /// SCU timer #0 mask.
    SCU_IC_MASK_TIMER_0         = 0x00000008,
    /// SCU timer #1 mask.
    SCU_IC_MASK_TIMER_1         = 0x00000010,
    /// SCU-DSP Program end mask.
    SCU_IC_MASK_DSP_END         = 0x00000020,
    /// Sound request mask.
    SCU_IC_MASK_SOUND_REQUEST   = 0x00000040,
    /// SMPC System manager mask.
    SCU_IC_MASK_SYSTEM_MANAGER  = 0x00000080,
    /// SMPC Pad mask.
    SCU_IC_MASK_PAD_INTERRUPT   = 0x00000100,
    /// SCU-DMA level 2 end mask.
    SCU_IC_MASK_LEVEL_2_DMA_END = 0x00000200,
    /// SCU-DMA level 1 end mask.
    SCU_IC_MASK_LEVEL_1_DMA_END = 0x00000400,
    /// SCU-DMA level 0 end mask.
    SCU_IC_MASK_LEVEL_0_DMA_END = 0x00000800,
    /// SCU-DMA illegal mask.
    SCU_IC_MASK_DMA_ILLEGAL     = 0x00001000,
    /// VDP1 sprite end mask.
    SCU_IC_MASK_SPRITE_END      = 0x00002000,
    /// A-Bus mask.
    SCU_IC_MASK_A_BUS           = 0x00008000,
    /// Defines all mask values.
    SCU_IC_MASK_ALL             = 0x0000BFFF
} scu_ic_mask_t;

/* GCC complains:
 *   Warning: ISO C restricts enumerator values to range of 'int'. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
/// @brief Interrupt status bits.
typedef enum scu_ic_status_reg_t {
    /// Value of 0 (zero).
    SCU_IC_IST_NONE            = 0x00000000UL,
    /// HBLANK-IN status bit.
    SCU_IC_IST_VBLANK_IN       = 0x00000001UL,
    /// VBLANK-OUT status bit.
    SCU_IC_IST_VBLANK_OUT      = 0x00000002UL,
    /// HBLANK-IN status bit.
    SCU_IC_IST_HBLANK_IN       = 0x00000004UL,
    /// SCU timer #0 status bit.
    SCU_IC_IST_TIMER_0         = 0x00000008UL,
    /// SCU timer #1 status bit.
    SCU_IC_IST_TIMER_1         = 0x00000010UL,
    /// SCU-DSP Program end status bit.
    SCU_IC_IST_DSP_END         = 0x00000020UL,
    /// Sound request status bit.
    SCU_IC_IST_SOUND_REQUEST   = 0x00000040UL,
    /// SMPC System manager status bit.
    SCU_IC_IST_SYSTEM_MANAGER  = 0x00000080UL,
    /// SMPC Pad status bit.
    SCU_IC_IST_PAD_INTERRUPT   = 0x00000100UL,
    /// SCU-DMA level 2 end status bit.
    SCU_IC_IST_LEVEL_2_DMA_END = 0x00000200UL,
    /// SCU-DMA level 1 end status bit.
    SCU_IC_IST_LEVEL_1_DMA_END = 0x00000400UL,
    /// SCU-DMA level 0 end status bit.
    SCU_IC_IST_LEVEL_0_DMA_END = 0x00000800UL,
    /// SCU-DMA illegal status bit.
    SCU_IC_IST_DMA_ILLEGAL     = 0x00001000UL,
    /// VDP1 sprite end status bit.
    SCU_IC_IST_SPRITE_END      = 0x00002000UL,
    // IST bit 16 + n is the A-Bus's external interrupt n, at vector 50H + n: SCU User's Manual Table 2.1 (p.27),
    // and Table 3.8 (p.59), "external interrupt 15 [...] to external interrupt 0" for bits 31-16. Figure 3.22's
    // callouts number the same bits 1 to 16 from bit 31 down, which libyaul's names took, so its _16 was bit 16;
    // these take the interrupt's own number, as scu_ic_interrupt_t does (#434).
    /// External interrupt 00 status bit (vector 50H, level 7).
    SCU_IC_IST_EXTERNAL_00     = 0x00010000UL,
    /// External interrupt 01 status bit (vector 51H, level 7).
    SCU_IC_IST_EXTERNAL_01     = 0x00020000UL,
    /// External interrupt 02 status bit (vector 52H, level 7).
    SCU_IC_IST_EXTERNAL_02     = 0x00040000UL,
    /// External interrupt 03 status bit (vector 53H, level 7).
    SCU_IC_IST_EXTERNAL_03     = 0x00080000UL,
    /// External interrupt 04 status bit (vector 54H, level 4).
    SCU_IC_IST_EXTERNAL_04     = 0x00100000UL,
    /// External interrupt 05 status bit (vector 55H, level 4).
    SCU_IC_IST_EXTERNAL_05     = 0x00200000UL,
    /// External interrupt 06 status bit (vector 56H, level 4).
    SCU_IC_IST_EXTERNAL_06     = 0x00400000UL,
    /// External interrupt 07 status bit (vector 57H, level 4).
    SCU_IC_IST_EXTERNAL_07     = 0x00800000UL,
    /// External interrupt 08 status bit (vector 58H, level 1).
    SCU_IC_IST_EXTERNAL_08     = 0x01000000UL,
    /// External interrupt 09 status bit (vector 59H, level 1).
    SCU_IC_IST_EXTERNAL_09     = 0x02000000UL,
    /// External interrupt 10 status bit (vector 5AH, level 1).
    SCU_IC_IST_EXTERNAL_10     = 0x04000000UL,
    /// External interrupt 11 status bit (vector 5BH, level 1).
    SCU_IC_IST_EXTERNAL_11     = 0x08000000UL,
    /// External interrupt 12 status bit (vector 5CH, level 1).
    SCU_IC_IST_EXTERNAL_12     = 0x10000000UL,
    /// External interrupt 13 status bit (vector 5DH, level 1).
    SCU_IC_IST_EXTERNAL_13     = 0x20000000UL,
    /// External interrupt 14 status bit (vector 5EH, level 1).
    SCU_IC_IST_EXTERNAL_14     = 0x40000000UL,
    /// External interrupt 15 status bit (vector 5FH, level 1).
    SCU_IC_IST_EXTERNAL_15     = 0x80000000UL
} scu_ic_status_reg_t;
#pragma GCC diagnostic pop

/// @brief SCU IC priority entry.
typedef struct scu_ic_priority {
    /// CPU `sr` register priority level mask.
    uint16_t sr_mask;
    /// SCU @ref IMS mask.
    scu_ic_interrupt_t scu_mask:16;
} __packed __aligned(4) scu_ic_priority_t;

static_assert(sizeof(scu_ic_priority_t) == 4);

/// @brief Callback type.
/// @see scu_ic_ihr_set
typedef void (*scu_ic_ihr_t)(void);

/// @brief Set the interrupt handler for the specified SCU related interrupt.
///
/// @details The handler is called by the BIOS's trampoline, below, through an
/// entry of Janus's (scu_ic_entries.sx) that keeps MACH and MACL: the
/// trampoline doesn't, and GCC's ABI lets a function in C change them, so a
/// handler that multiplies would change them under the code it interrupted
/// (#424). The function should @em not use `rte` to return, unlike
/// @ref cpu_intc_ihr_set. @p vector is one of @ref scu_ic_interrupt_t's, the
/// A-Bus's external interrupts among them (#425): any other stops the program
/// with the crash's report, "Vector refused: ...", in every build, one with
/// NDEBUG too, and with no assert of its own (none is left there). An external
/// interrupt's handler writes 1 to AIACK for the next one to come (SCU User's
/// Manual, 3.6, p.61).
//? Not seen on a console: that AIACK holds the next A-Bus interrupt back, which the native doesn't model (#288).
///
/// It's possible to use @ref cpu_intc_ihr_set to set an SCU related interrupt. Such a handler writes @ref IMS
/// for the SCU to pass that source again: on the console a source taken is held until IMS is written, and the
/// BIOS's trampoline below writes it as it enters and leaves (sdk/tests/scu_mask_chg 0.2.0, 16-12-2026, #822).
///
/// Below is the disassembly of the BIOS function.
///
/// @code
/// 0x06000794: shll2 r4
/// 0x06000796: tst r5, r5
/// 0x06000798: bf 0x0600079C
/// 0x0600079A: mov.l @(0x014, pc), r5 ! 0x060007AC -> Pointer to empty handler
/// 0x0600079C: mov.l @(0x008, pc), r0 ! 0x060007A4 -> Table of handlers at 0x06000A00
/// 0x0600079E: rts
/// 0x060007A0: mov.l r5, @(r0, r4)
/// 0x060007A2: nop
/// 0x060007A4: 0x06000900
/// 0x060007A8: 0x20000600
/// 0x060007AC: 0x0600083C
/// @endcode
///
/// The actual handler is located at `0x060008F4`:
///
/// @code
/// 0x060008F0: mov.l r0, @-r15
/// 0x060008F2: mov #0x42, r0
/// 0x060008F4: mov.l r1, @-r15        ! Start of handler
/// 0x060008F6: mov.l @(0x064, pc), r1 ! 0x06000958 -> 0x06000348 (SCU interrupt mask)
/// 0x060008F8: mov.l r2, @-r15
/// 0x060008FA: mov.l @r1, r2
/// 0x060008FC: mov.l r3, @-r15
/// 0x060008FE: mov.l r2, @-r15        ! Store initial mask value for trampoline epilogue
/// 0x06000900: mov.l r4, @-r15
/// 0x06000902: mov.l @(0x060, pc), r3 ! 0x06000960 -> 0x06000980
/// 0x06000904: mov.l r5, @-r15
/// 0x06000906: shll2 r0
/// 0x06000908: mov.l @(r0, r3), r3
/// 0x0600090A: mov.l @(0x054, pc), r5 ! 0x0600095C -> 0x25FE00A0 (IMS I/O register)
/// 0x0600090C: mov r3, r4
/// 0x0600090E: shlr16 r3
/// 0x06000910: ldc r3, sr
/// 0x06000912: exts.w r4, r4
/// 0x06000914: or r4, r2
/// 0x06000916: mov.l r2, @r1
/// 0x06000918: mov.l r2, @r5
/// 0x0600091A: mov.l @(0x050, pc), r3 ! 0x06000968, value -> 0x06000900
/// 0x0600091C: mov.l r6, @-r15
/// 0x0600091E: mov.l @(r0, r3), r6
/// 0x06000920: mov.l r7, @-r15
/// 0x06000922: sts.l pr, @-r15
/// 0x06000924: jsr @r6                ! Call user set handler
/// 0x06000926: stc.l gbr, @-r15
/// 0x06000928: ldc.l @r15+, gbr
/// 0x0600092A: lds.l @r15+, pr
/// 0x0600092C: mov.l @r15+, r7
/// 0x0600092E: mov.w @(0x026, pc), r0 ! 0x06000954, value: 0x00F0
/// 0x06000930: mov.l @r15+, r6
/// 0x06000932: mov.l @(0x028, pc), r3 ! 0x06000958, value: 0x06000348
/// 0x06000934: mov.l @r15+, r5
/// 0x06000936: mov.l @(0x028, pc), r1 ! 0x0600095C, value: 0x25FE00A0
/// 0x06000938: mov.l @r15+, r4
/// 0x0600093A: mov.l @r15+, r2
/// 0x0600093C: ldc r0, sr             ! Disables interrupts
/// 0x0600093E: mov.l r2, @r3
/// 0x06000940: mov.l @r15+, r3
/// 0x06000942: mov.l r2, @r1
/// 0x06000944: mov.l @r15+, r2
/// 0x06000946: mov.l @r15+, r1
/// 0x06000948: mov.l @r15+, r0
///
/// 0x0600094A: rte                    ! Default handler
/// 0x0600094C: nop
/// @endcode
///
/// @warning Do not use this function to set your interrupt handler, unless
/// there is an explicit need to do so. To see which functions and macros to use
/// for each interrupt, see @ref SCU_IC_HELPERS.
///
/// @param vector The vector number.
/// @param ihr    The interrupt handler.
///
/// ### Example
/// @code{.c}
/// static void vblank_in(void)
/// {
/// 	// no rte: the BIOS's trampoline returns
/// }
///
/// static void start(void)
/// {
/// 	// over Janus's own handler: only when the program must
/// 	scu_ic_ihr_set(SCU_IC_INTERRUPT_VBLANK_IN, vblank_in);
/// }
/// @endcode
extern void scu_ic_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr);

/// @brief Clear the interrupt handler for the specified SCU related interrupt.
///
/// @details This is a BIOS call.
///
/// @warning Do not use this function to clear your interrupt handler, unless
/// there is an explicit need to do so. To see which functions and macros to use
/// for each interrupt, see @ref SCU_IC_HELPERS.
///
/// @param vector The vector number.
///
/// ### Example
/// @code{.c}
/// // only when no helper of SCU_IC_HELPERS clears this vector
/// scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);
/// @endcode
static inline void __always_inline
scu_ic_ihr_clear(scu_ic_interrupt_t vector)
{
    scu_ic_ihr_set(vector, NULL);
}

/// @brief Obtain the interrupt handler for the specified SCU related interrupt.
///
/// @details The handler @ref scu_ic_ihr_set was given, not the entry that
/// calls it (#424); what was set without it, such as the BIOS's default, is
/// what the BIOS gives.
///
/// @param vector The vector, one of @ref scu_ic_interrupt_t's: any other stops
/// the program, as @ref scu_ic_ihr_set does.
/// @return The handler set for @p vector through scu_ic_ihr_set(), or what the BIOS's table holds when
/// none was.
///
/// ### Example
/// @code{.c}
/// scu_ic_ihr_t handler = scu_ic_ihr_get(SCU_IC_INTERRUPT_VBLANK_IN); // never called from C
/// @endcode
extern scu_ic_ihr_t scu_ic_ihr_get(scu_ic_interrupt_t vector);

/// @brief Write a mask value the SCU I/O register @ref IMS.
///
/// @details This is a BIOS call.
///
/// @param mask The 32-bit mask.
///
/// ### Example
/// @code{.c}
/// scu_ic_mask_set(scu_ic_mask_get() | SCU_IC_MASK_SPRITE_END); // the sprite end masked, the others kept
/// @endcode
static inline void __always_inline
scu_ic_mask_set(scu_ic_mask_t mask)
{
    __register uint32_t * const bios_address = (uint32_t *)0x06000340;

    ((void (*)(uint32_t))*bios_address)(mask);
}

/// @brief Change the mask value in the SCU I/O register @ref IMS.
///
/// @details The @p and_mask is the 32-bit mask value that enables/disables
/// (masks) interrupts, while @p or_mask is the 32-bit mask value that enables
/// interrupts.
///
/// Effectively, the function does the following,
/// @code
/// SCU(IMS) = (SCU(IMS) & and_mask) | or_mask;
/// @endcode
///
/// To disable (mask) the @ref SCU_IC_MASK_VBLANK_IN interrupt,
/// @code{.c}
/// scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_VBLANK_IN);
/// @endcode
///
/// To unmask (enable) @ref SCU_IC_MASK_VBLANK_IN, but mask @ref SCU_IC_MASK_SPRITE_END,
/// @code{.c}
/// scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_VBLANK_IN, SCU_IC_MASK_SPRITE_END);
/// @endcode
///
/// To mask all interrupts,
/// @code{.c}
/// scu_ic_mask_chg(SCU_IC_MASK_NONE, SCU_IC_MASK_ALL);
/// @endcode
///
/// To unmask all interrupts:
/// @code{.c}
/// scu_ic_mask_chg(SCU_IC_MASK_NONE, SCU_IC_MASK_NONE);
/// @endcode
///
/// What it does to @ref IST (#780), measured on the console (SAROO,
/// 15-12-2026, sdk/tests/scu_mask_chg, 4 runs a case, SR's mask at 15 from
/// the fire until after the call, so that nothing could take the interrupt):
/// timer 0 fired while masked, and once this call unmasked it, its bit read 0
/// and the interrupt was taken once when SR's mask opened (4 of 4), the same
/// as IMS written directly. So a fire that comes while a source is masked is
/// not lost when this call unmasks it: a setter that masks a source for a
/// while and unmasks it here takes a fire that came in between. The bit
/// stayed 1 when the call kept timer 0 masked and when it unmasked another
/// source (4 of 4 each).
/// The native emulator gives these rows too since #822 (16-12-2026); before it, the call lost that fire there.
//? The console's BIOS version wasn't recorded.
///
/// This is a BIOS call.
///
/// @param and_mask The bitwise AND mask.
/// @param or_mask  The bitwise OR mask.
///
/// ### Example
/// @code{.c}
/// scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_VBLANK_IN);
/// @endcode
static inline void __always_inline
scu_ic_mask_chg(scu_ic_mask_t and_mask, scu_ic_mask_t or_mask)
{
    __register uint32_t * const bios_address = (uint32_t *)0x06000344;

    ((void (*)(uint32_t, uint32_t))*bios_address)(and_mask, or_mask);
}

/// @brief Obtain the SCU @ref IMS mask.
///
/// @details This is a BIOS call.
///
/// @returns The 32-bit mask value.
///
/// ### Example
/// @code{.c}
/// scu_ic_mask_t mask = scu_ic_mask_get();
/// if ((mask & SCU_IC_MASK_SPRITE_END) != 0) {
/// 	// the VDP1's sprite end interrupt is masked
/// }
/// @endcode
static inline scu_ic_mask_t __always_inline
scu_ic_mask_get(void)
{
    __register uint32_t * const bios_address = (uint32_t *)0x06000348;

    return (scu_ic_mask_t)*bios_address;
}

/// @brief Obtain the 32-bit SCU @ref IST value.
/// @returns The 32-bit SCU @ref IST value.
///
/// ### Example
/// @code{.c}
/// scu_ic_status_reg_t ist = scu_ic_status_get();
/// if (ist & SCU_IC_IST_VBLANK_IN) {
/// 	// VBLANK-IN fired.
/// }
/// @endcode
static inline scu_ic_status_reg_t __always_inline
scu_ic_status_get(void)
{
    return (scu_ic_status_reg_t)MEMORY_READ(32, SCU(IST));
}

/// @brief Write to the SCU @ref IST register.
///
/// @details A bit written 0 resets that interrupt, one written 1 keeps its status (SCU User's Manual, Table 3.8,
/// p. 59). An interrupt that is waiting, masked in @ref IMS, is lost with its bit: written from a V-blank-in callback
/// that lasts past the V-blank-out, a 0 in SCU_IC_IST_VBLANK_OUT loses that frame's V-blank-out (#1006).
///
/// @param value The 32-bit-value.
///
/// ### Example
/// @code{.c}
/// scu_ic_status_set(~SCU_IC_IST_TIMER_0); // timer 0's status reset, the others kept
/// @endcode
static inline void __always_inline
scu_ic_status_set(scu_ic_status_reg_t value)
{
    MEMORY_WRITE(32, SCU(IST), value);
}

/// @brief Change value in the SCU @ref IST register.
///
/// @details Resets the bits that are 0 in both masks and leaves the others as they are: a 0 written to an IST bit
/// resets that interrupt and a 1 keeps its status (SCU User's Manual, Table 3.8, p. 59), so no write sets one. It is
/// one write, without a read of @ref IST before it: an interrupt that rose between the read and the write was written
/// 0 and lost, the V-blank-out's among them while the V-blank-in's handler masks it (#1006, 10 in 60 with this call
/// made all along the handler, sdk/tests/vblank_late).
///
/// @param and_mask 0 in each bit to reset.
/// @param or_mask  1 in each bit to keep whatever @p and_mask says.
///
/// ### Example
/// @code{.c}
/// scu_ic_status_chg(~SCU_IC_IST_TIMER_0, SCU_IC_IST_NONE); // timer 0's status reset, the others kept
/// @endcode
static inline void __always_inline
scu_ic_status_chg(scu_ic_status_reg_t and_mask, scu_ic_status_reg_t or_mask)
{
    MEMORY_WRITE(32, SCU(IST), and_mask | or_mask);
}

/// @brief Obtain a read-only pointer to the priority table.
///
/// @details The priority table is 128 bytes. Each priority table entry is
/// 32-bits and is split between SR and SCU interrupt mask. Upper 16-bits is the
/// SR interrupt mask value, and the lower 16-bits is the SCU interrupt mask
/// value and is signed extended.
///
/// As an exmple, for @em HBLANK-IN, disable all interrupts, but allow @em
/// VBLANK-IN and @em VBLANK-OUT.
///
/// This is a BIOS call.
///
/// @returns A read-only pointer to the priority table.
///
/// ### Example
/// @code{.c}
/// const scu_ic_priority_t *table = scu_ic_priority_table_get(); // an entry for each vector from 40H
/// uint16_t sr_mask = table[SCU_IC_INTERRUPT_HBLANK_IN - SCU_IC_INTERRUPT_VBLANK_IN].sr_mask;
/// @endcode
static inline const scu_ic_priority_t * __always_inline
scu_ic_priority_table_get(void)
{
    __register scu_ic_priority_t * const bios_address =
      (scu_ic_priority_t *)0x06000A80;

    return bios_address;
}

/// @brief Set the priority table.
/// @details For a detailed explanation, see @ref scu_ic_priority_table_get.
///
/// The size of the table is irrelevant, as only 128 bytes will be considered.
///
/// This is a BIOS call.
///
/// @param table Pointer to the priority table.
///
/// ### Example
/// @code{.c}
/// static scu_ic_priority_t table[32]; // the BIOS reads 128 bytes
/// memcpy(table, scu_ic_priority_table_get(), sizeof table);
/// table[SCU_IC_INTERRUPT_HBLANK_IN - SCU_IC_INTERRUPT_VBLANK_IN].sr_mask = 0x00F0; // SR's I3-I0 at 15
/// scu_ic_priority_table_set(table);
/// @endcode
static inline void __always_inline
scu_ic_priority_table_set(const scu_ic_priority_t *table)
{
    __register uint32_t * const bios_address = (uint32_t *)0x06000280;

    ((void (*)(const scu_ic_priority_t *))*bios_address)(table);
}

/// @}

__END_DECLS

#endif /* !_JANUS_SCU_IC_H_ */
