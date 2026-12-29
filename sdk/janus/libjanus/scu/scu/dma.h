/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_SCU_DMA_H_
#define _JANUS_SCU_DMA_H_

/// @file
/// @brief SCU-DMA transfers between HWRAM, A-bus and B-bus: configuration, start factors, strides, and
/// control.

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scu/map.h>
#include <scu/ic.h>
#include <scu/dma_rules.h>

__BEGIN_DECLS

/// @defgroup SCU_DMA SCU DMA
/// SCU-DMA should be activated by the Master CPU.
///
/// -# SCU-DMA is for transfers between different buses:
///   - HWRAM ↔ A-bus
///   - HWRAM ↔ B-bus
///   - A-bus ↔ B-bus
/// -# Writing to the A-Bus is prohibited.
/// -# Sega's bulletin prohibits reading the VDP2. The console did read its VRAM right, 64 bytes into HWRAM, direct
///    and indirect (sdk/tests/scu_dma_illegal, #286). //? Its colour RAM, its registers and longer reads are not
///    measured on a console: sdk/tests/console_probes's dma_vdp2 asks it (#808).
/// -# Reading from or writing to LWRAM locks up the machine.
/// -# A call that gives the DMA a transfer it doesn't take asserts, naming the source, the destination, the size or the
///    alignment: scu_dma_config_set() (and so scu_dma_config_start() and scu_dma_transfer()), vdp_dma_enqueue(),
///    vdp_dma_xfer_enqueue() and vdp1_sync_cmdt_put(). The rules, each with its manual and page, are dma_rules.h's
///    (#1154). An indirect table's entries are not looked at, only the table's address.
/// -# The write address add values allowed depend on the area the
///    DMA accesses:
///   - HWRAM                            → 0x02 allowed
///   - External areas 1 to 3            → 0x02 allowed
///   - External area 4 (A-bus I/O area) → only 0x00 and 0x02 allowed
///   - VDP1, VDP2, SCSP                 → any value is allowed

/// @addtogroup SCU_DMA
/// @{

/// @brief The number of SCU-DMA levels.
#define SCU_DMA_LEVEL_COUNT (3)

/* The bits of a level's set registers that Janus writes (SCU User's Manual, third version, 1994: DxAD Figure 3.5,
 * p. 42, and Tables 3.2 and 3.3, p. 43; DxEN Figure 3.9, p. 45; DxMD Figure 3.10 and Table 3.4, p. 46; the register
 * list, p. 163) (#784) */

/// @brief DxAD's read address add value, DxRA (bit 8): 1 adds 4 bytes after each read, 0 nothing (Table 3.2, p. 43).
#define SCU_DMA_DNAD_RA      (0x00000100UL)
/// @brief DxAD's write address add value, DxWA (bits 2-0): a @ref scu_dma_stride_t (Table 3.3, p. 43).
#define SCU_DMA_DNAD_WA_MASK (0x00000007UL)

/// @brief DxEN's enable bit (bit 8, Figure 3.9, p. 45).
#define SCU_DMA_DNEN_EN      (0x00000100UL)
/// @brief DxEN's start bit, DxGO (bit 0): starts the level once, when its start factor is 111B (p. 45).
#define SCU_DMA_DNEN_GO      (0x00000001UL)

/// @brief DxMD's mode bit, DxMOD (bit 24): 0 direct mode, 1 indirect mode (Figure 3.10, p. 46; p. 163).
#define SCU_DMA_DNMD_MOD     (0x01000000UL)
/// @brief DxMD's read address update bit, DxRUP (bit 16): with 1 the register holds, after the transfer, the address
/// the transfer reached; with 0 the one it started from (p. 46; p. 163).
#define SCU_DMA_DNMD_RUP     (0x00010000UL)
/// @brief DxMD's write address update bit, DxWUP (bit 8): the same for the write address, which in indirect mode is
/// the table's: with 1 a restart goes on past the entries done, with 0 it runs the table again (p. 24; p. 46).
#define SCU_DMA_DNMD_WUP     (0x00000100UL)
/// @brief DxMD's start factor, DxFT2-0 (bits 2-0): a @ref scu_dma_start_factor_t (Table 3.4, p. 46).
#define SCU_DMA_DNMD_FT_MASK (0x00000007UL)

/* DSTA's flags (the same manual: Figure 3.13, p. 48, its 13 items from bit 31 down, and Figure 1.9, p. 9; each
 * flag's bit in its description, pp. 48-49, and in the register list, pp. 163-164) (#799).
 * D1WT's description gives bit 19 (p. 49) and the register list bit 9 (p. 164): bit 9 is taken, the one the figure's
 * order allows (item 8, between D2MV's bit 12 and D1MV's bit 8) and the one Janus has always read.
 * //? DDWT and DDMV, the DSP side's items 12 and 13, sit below D0MV's bit 4 in the figure; the page that gives their
 * //? bits (p. 50) is missing from htmlsaturn's copy of the manual, so bits 1 and 0 are Janus's own values, as the
 * //? native emulator reads them too (emu/src/system_bus/system_bus.cpp, SCU_DSTA_DDWT), not read in the text. */

/// @brief DSTA's DSP-bus access flag, DACSD (bit 22): a DMA is accessing the DSP bus (p. 48).
#define SCU_DMA_DSTA_DACSD      (0x00400000UL)
/// @brief DSTA's B-bus access flag, DACSB (bit 21): a DMA is accessing the B-bus (p. 48).
#define SCU_DMA_DSTA_DACSB      (0x00200000UL)
/// @brief DSTA's A-bus access flag, DACSA (bit 20): a DMA is accessing the A-bus (p. 48).
#define SCU_DMA_DSTA_DACSA      (0x00100000UL)
/// @brief The first bit of DSTA's three bus access flags, DACSA: the flags read as a @ref scu_dma_bus_t from it.
#define SCU_DMA_DSTA_DACS_SHIFT (20)
/// @brief DSTA's three bus access flags, DACSA to DACSD, once shifted down by @ref SCU_DMA_DSTA_DACS_SHIFT.
#define SCU_DMA_DSTA_DACS_MASK  (0x00000007UL)
/// @brief DSTA's level 1 interrupt flag, D1BK (bit 17): level 1 is interrupted by a higher level (p. 49).
#define SCU_DMA_DSTA_D1BK       (0x00020000UL)
/// @brief DSTA's level 0 interrupt flag, D0BK (bit 16): level 0 is interrupted by a higher level (p. 49).
#define SCU_DMA_DSTA_D0BK       (0x00010000UL)
/// @brief DSTA's level 2 standby flag, D2WT (bit 13, p. 49; p. 164).
#define SCU_DMA_DSTA_D2WT       (0x00002000UL)
/// @brief DSTA's level 2 operation flag, D2MV (bit 12, p. 49; p. 164).
#define SCU_DMA_DSTA_D2MV       (0x00001000UL)
/// @brief DSTA's level 1 standby flag, D1WT (bit 9, p. 164; see above for p. 49's bit 19).
#define SCU_DMA_DSTA_D1WT       (0x00000200UL)
/// @brief DSTA's level 1 operation flag, D1MV (bit 8, p. 49; p. 163).
#define SCU_DMA_DSTA_D1MV       (0x00000100UL)
/// @brief DSTA's level 0 standby flag, D0WT (bit 5, p. 49; p. 163).
#define SCU_DMA_DSTA_D0WT       (0x00000020UL)
/// @brief DSTA's level 0 operation flag, D0MV (bit 4, p. 163).
#define SCU_DMA_DSTA_D0MV       (0x00000010UL)
/// @brief DSTA's DSP side DMA standby flag, DDWT (item 12 of Figure 3.13, bit 1: see above).
#define SCU_DMA_DSTA_DDWT       (0x00000002UL)
/// @brief DSTA's DSP side DMA operation flag, DDMV (item 13 of Figure 3.13, bit 0: see above).
#define SCU_DMA_DSTA_DDMV       (0x00000001UL)

/// @brief The flags scu_dma_level0_busy() reads: level 0 interrupted, on standby or in operation. All 0 is the
/// level stopped (p. 49).
#define SCU_DMA_DSTA_LEVEL0_BUSY (SCU_DMA_DSTA_D0BK | SCU_DMA_DSTA_D0WT | SCU_DMA_DSTA_D0MV)
/// @brief The flags scu_dma_level1_busy() reads: level 1 interrupted, on standby or in operation. All 0 is the
/// level stopped (p. 49).
#define SCU_DMA_DSTA_LEVEL1_BUSY (SCU_DMA_DSTA_D1BK | SCU_DMA_DSTA_D1WT | SCU_DMA_DSTA_D1MV)
/// @brief The flags scu_dma_level2_busy() reads: level 2 on standby or in operation; it has no interrupt flag,
/// no level being above it. Both 0 is the level stopped (p. 49).
#define SCU_DMA_DSTA_LEVEL2_BUSY (SCU_DMA_DSTA_D2WT | SCU_DMA_DSTA_D2MV)
/* //? D0BK is level 0's interrupt flag, not the DSP's (Figure 3.13 gives the DSP side no interrupt flag); why Janus's
 * //? DSP wait reads it too is not known. Kept, the value it has always had (#799 names, changes nothing). */
/// @brief The flags scu_dma_dsp_busy() reads: the DSP side's standby and operation flags, and D0BK.
#define SCU_DMA_DSTA_DSP_BUSY    (SCU_DMA_DSTA_D0BK | SCU_DMA_DSTA_DDWT | SCU_DMA_DSTA_DDMV)

/// @brief SCU-DMA transfer mode.
typedef enum scu_dma_mode {
    /// @brief SCU-DMA direct mode.
    SCU_DMA_MODE_DIRECT   = 0x00,
    /// @brief SCU-DMA indirect mode.
    SCU_DMA_MODE_INDIRECT = 0x01
} scu_dma_mode_t;

/// @brief SCU-DMA transfer space.
typedef enum scu_dma_space {
    /// @brief SCU-DMA transfer space to CS2 (Chip Select), A-Bus.
    SCU_DMA_SPACE_BUS_A,
    /// @brief SCU-DMA transfer space to B-Bus.
    SCU_DMA_SPACE_BUS_B,
    /// @brief SCU-DMA transfer space to CPU-Bus.
    SCU_DMA_SPACE_BUS_CPU
} scu_dma_space_t;

/// @brief SCU-DMA starting factors.
typedef enum scu_dma_start_factor {
    /// @brief Start DMA transfer at VBLANK-IN.
    SCU_DMA_START_FACTOR_VBLANK_IN       = 0x00,
    /// @brief Start DMA transfer at VBLANK-OUT.
    SCU_DMA_START_FACTOR_VBLANK_OUT      = 0x01,
    /// @brief Start DMA transfer at HBLANK-IN.
    SCU_DMA_START_FACTOR_HBLANK_IN       = 0x02,
    /// @brief Start DMA transfer at SCU timer #0.
    SCU_DMA_START_FACTOR_TIMER_0         = 0x03,
    /// @brief Start DMA transfer at SCU timer #1.
    SCU_DMA_START_FACTOR_TIMER_1         = 0x04,
    /// @brief Start DMA transfer at sound request.
    SCU_DMA_START_FACTOR_SOUND_REQ       = 0x05,
    /// @brief Start DMA transfer at VDP1 sprite end.
    SCU_DMA_START_FACTOR_SPRITE_DRAW_END = 0x06,
    /// @brief Start DMA transfer immediately.
    SCU_DMA_START_FACTOR_ENABLE          = 0x07
} scu_dma_start_factor_t;

/// @brief SCU-DMA transfer stride.
typedef enum scu_dma_stride {
    /// @brief Do not add to read/write addresses.
    SCU_DMA_STRIDE_0_BYTES   = 0x00,
    /// @brief 2-byte stride.
    SCU_DMA_STRIDE_2_BYTES   = 0x01,
    /// @brief 4-byte stride.
    SCU_DMA_STRIDE_4_BYTES   = 0x02,
    /// @brief 8-byte stride.
    SCU_DMA_STRIDE_8_BYTES   = 0x03,
    /// @brief 16-byte stride.
    SCU_DMA_STRIDE_16_BYTES  = 0x04,
    /// @brief 32-byte stride.
    SCU_DMA_STRIDE_32_BYTES  = 0x05,
    /// @brief 64-byte stride.
    SCU_DMA_STRIDE_64_BYTES  = 0x06,
    /// @brief 128-byte stride.
    SCU_DMA_STRIDE_128_BYTES = 0x07
} scu_dma_stride_t;

/// @brief The write address add value (DxWA) a copy into @p dst needs to arrive whole.
/// @details On the B-bus the SCU writes in the bus's units and adds DxWA after each (SCU User's Manual, p. 43, and
/// Figure 3.8, p. 45), 16 bits: the manual's example writes 2 bytes into each of 32 tables 20H apart with 105H
/// (Figure 2.10, p. 26). So a copy takes 2 bytes. Anywhere else it writes long words,
/// and DxWA must be 010B, 4 bytes (Table 3.3, p. 43). The manual's own indirect example writes work RAM-H with 101H
/// (p. 21), but the console disagrees: with 001B it wrote each long word at its address rounded down to 4, the next
/// 2 bytes on, so a copy of more than 4 bytes into work RAM-H did not arrive whole (spec/sgl/system.md,
/// slTransferEntry, #772). The hardware wins: 010B (#788).
/// @param dst The destination, any partition of the address (cache or cache-through).
/// @returns @ref SCU_DMA_STRIDE_2_BYTES for the B-bus, @ref SCU_DMA_STRIDE_4_BYTES elsewhere.
///
/// ### Example
/// @code{.c}
/// scu_dma_stride_t stride = scu_dma_write_stride_get(VDP1_VRAM(0)); // SCU_DMA_STRIDE_2_BYTES: the B-bus
/// @endcode
static inline scu_dma_stride_t __always_inline
scu_dma_write_stride_get(uintptr_t dst)
{
    const uintptr_t address = dst & SCU_DMA_ADDRESS_MASK;

    if ((address >= SCU_DMA_BUS_B_FIRST) && (address < SCU_DMA_BUS_B_END)) {
        return SCU_DMA_STRIDE_2_BYTES;
    }

    return SCU_DMA_STRIDE_4_BYTES;
}

/// @brief SCU-DMA transfer update type.
typedef enum scu_dma_update {
    /// @brief Do not update read or write address.
    SCU_DMA_UPDATE_NONE = 0x00000000UL,
    /// @brief Read address update.
    SCU_DMA_UPDATE_RUP  = SCU_DMA_DNMD_RUP,
    /// @brief Write address update.
    SCU_DMA_UPDATE_WUP  = SCU_DMA_DNMD_WUP
} scu_dma_update_t;

/// @brief The bit that signifies the end of the transfer table.
///
/// @details This bit must be set in @ref scu_dma_xfer_t.src.
///
/// @warning Forgetting to bitwise OR this value to the last @ref
/// scu_dma_xfer_t.src in the table @em will result in the machine locking up.
#define SCU_DMA_INDIRECT_TABLE_END (0x80000000UL)

/* An indirect table entry's byte count has 20 bits on every level, 0 standing for the largest, 100000H (Sega Saturn
 * Technical Bulletin #39, 06-05-1996, Figure 1, htmlsaturn's docs/Sattechs.md; #275). A longer count would keep only
 * its low 20 bits (#797). */
/// @brief The most bytes one entry of an indirect table moves on any level: 100000H, written as its low 20 bits, 0.
#define SCU_DMA_INDIRECT_LEN_MAX (0x00100000UL)

/// @brief Different busses.
typedef enum scu_dma_bus {
    /// @brief None.
    SCU_DMA_BUS_NONE = 0x00,
    /// @brief A-Bus.
    SCU_DMA_BUS_A    = 0x01,
    /// @brief B-Bus.
    SCU_DMA_BUS_B    = 0x02,
    /// @brief SCU-DSP Bus.
    SCU_DMA_BUS_DSP  = 0x04
} scu_dma_bus_t;

/// @brief Initializer for @ref scu_dma_xfer_t.
///
/// @details This macro can be used in direct or indirect mode.
///
/// @param _len The length.
/// @param _dst The memory transfer destination address.
/// @param _src The memory transfer source address.

#define SCU_DMA_MODE_XFER_INITIALIZER(_len, _dst, _src) {                      \
    .len = (_len),                                                             \
    .dst = (uint32_t)(_dst),                                                   \
    .src = (uint32_t)(_src)                                                    \
}

/// @brief End Initializer for @ref scu_dma_xfer_t.
///
/// @details Terminates the transfer table for when the level is in indirect
/// mode.
///
/// @param _len The length.
/// @param _dst The memory transfer destination address.
/// @param _src The memory transfer source address.

#define SCU_DMA_MODE_XFER_END_INITIALIZER(_len, _dst, _src) {                  \
    .len = _len,                                                               \
    .dst = (uint32_t)(_dst),                                                   \
    .src = SCU_DMA_INDIRECT_TABLE_END | (uint32_t)(_src)                       \
}

/// @brief SCU-DMA level representing one of the 3 levels.
typedef uint32_t scu_dma_level_t;

/// @brief A SCU-DMA handle representing a copy of the level's SCU-DMA
/// registers.
///
/// @details After configuring with @ref scu_dma_config_buffer using @ref
/// scu_dma_level_cfg_t, the end result is a handle.
///
/// @see scu_dma_config_buffer
/// @see scu_dma_config_set
typedef scu_dma_ioregs_t scu_dma_handle_t;

/// @brief The 3-tuple represents a single transfer in direct or indirect
/// transfer.
///
/// @details When a SCU-DMA level is configured to operate in
/// direct mode (@ref scu_dma_level_cfg_t.mode), then this structure
/// represents one transfer.
///
/// However, when the mode is @ref SCU_DMA_MODE_INDIRECT, then this structure
/// represents possibly one of many transfers contiguously laid out in memory as
/// a @em table of transfers.
typedef struct scu_dma_xfer {
    /// Transfer length.
    uint32_t len;

    /// Memory transfer destination address.
    uint32_t dst;

    /// @brief Memory transfer source address.
    ///
    /// @details When in indirect mode, the last entry @em must be bitwise
    /// OR'd with the memory transfer source address and @ref
    /// scu_dma_xfer_t.src with @ref SCU_DMA_INDIRECT_TABLE_END. Otherwise,
    /// the machine @em will lock up.
    uint32_t src;
/* The alignment must be 4 bytes as the entries in the table are packed
 * together */
} __packed __aligned(4) scu_dma_xfer_t;

/// The transfer type.
typedef union scu_dma_xfer_type {
    /// When indirect mode is used via @ref scu_dma_level_cfg_t.mode, use
    /// this to point to the transfer table.
    scu_dma_xfer_t *indirect;

    /// When indirect mode is used via @ref scu_dma_level_cfg_t.mode, use
    /// this to set the 3-tuple.
    scu_dma_xfer_t direct;
} scu_dma_xfer_type_t;

/* The indirect table's boundary is the bulletin's (No. 25), which replaced the note's 16 bytes for one transfer (the
 * next power of two over 12) with 32 at the least (#798). //? What the SCU does with a table off its boundary (the old
 * note said the machine locks up) is said by neither the manual nor the bulletin, and was not measured. */
/// @brief Defines a SCU-DMA level configuration.
///
/// @details Details goes here.
///
/// @warning
/// + When in indirect mode,
///   - The last entry in the transfer table @em must be bitwise OR'd with the
///     memory transfer source address and @ref scu_dma_xfer_t.src with @ref
///     SCU_DMA_INDIRECT_TABLE_END. Otherwise, the machine @em will lock up.
///
///   - The table of transfers (@ref scu_dma_xfer_type_t.indirect) must start
///     on a boundary that grows with its size: Sega's bulletin on the SCU
///     (No. 25, htmlsaturn's docs/Sattechs.md) asks for the smallest of 32,
///     64, 128, 256, ... bytes that is not below the table's size, 12 bytes a
///     transfer. So 32 bytes is the least, even for one transfer: 32 for up to
///     2 transfers (24 bytes), 64 for 3 to 5, 256 for 11 to 21, 1024 for 43
///     to 85. dma_queue_table_align (sys/dma-queue.h) gives it for a number of
///     transfers.
///
///     When allocating dynamically, use memalign() with that boundary.
///     Otherwise, when statically allocating, use the `__aligned` GCC
///     attribute.
typedef struct scu_dma_level_cfg {
    /// Transfer space.
    scu_dma_space_t space:3;
    /// Transfer mode.
    scu_dma_mode_t mode:8;
    /// Transfer stride.
    scu_dma_stride_t stride:8;
    /// Transfer update.
    scu_dma_update_t update;
    /// Transfer 3-tuple.
    scu_dma_xfer_type_t xfer;
} __packed __aligned(4) scu_dma_level_cfg_t;

static_assert(sizeof(scu_dma_level_cfg_t) == 20);

/// @brief Callback type.
/// @see scu_dma_illegal_set
typedef void (*scu_dma_ihr_t)(void);

/// @brief Callback type.
/// @see scu_dma_config_set
/// @see scu_dma_level_end_set
typedef void (*scu_dma_callback_t)(void *work);

/// @brief Stop a specific SCU-DMA level.
///
/// @param level The SCU-DMA level.
///
/// ### Example
/// @code{.c}
/// static uint32_t tiles[256]; // the program's tiles in work RAM-H
/// scu_dma_transfer(1, (void *)VDP2_VRAM_ADDR(0, 0), tiles, sizeof tiles);
/// scu_dma_level_stop(1); // the copy stops wherever it has got to
/// @endcode
extern void scu_dma_level_stop(scu_dma_level_t level);

/// @brief Obtain the 32-bit SCU @ref DSTA value.
/// @returns The 32-bit SCU @ref DSTA value.
///
/// ### Example
/// @code{.c}
/// uint32_t status = scu_dma_status_get();
/// @endcode
static inline uint32_t __always_inline
scu_dma_status_get(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return scu_ioregs->dsta;
}

/// @brief Obtain the status of SCU-DSP DMA.
/// @returns Whether SCU-DSP DMA is in operation, on standby, or interrupted to
/// background.
///
/// ### Example
/// @code{.c}
/// uint32_t busy = scu_dma_dsp_busy();
/// @endcode
static inline uint32_t __always_inline
scu_dma_dsp_busy(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return (scu_ioregs->dsta & SCU_DMA_DSTA_DSP_BUSY);
}

/// @brief Wait until SCU-DSP DMA is no longer in operation/standby.
///
/// ### Example
/// @code{.c}
/// scu_dma_dsp_wait();
/// @endcode
static inline void __always_inline
scu_dma_dsp_wait(void)
{
    while ((scu_dma_dsp_busy()) != 0x00000000);
}

/// @brief Obtain which bus(es) are being accessed during DMA.
/// @returns The mask of bus(es) that are being accessed during DMA.
///
/// ### Example
/// @code{.c}
/// scu_dma_bus_t bus = scu_dma_bus_access_busy();
/// @endcode
static inline scu_dma_bus_t __always_inline
scu_dma_bus_access_busy(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return (scu_dma_bus_t)((scu_ioregs->dsta >> SCU_DMA_DSTA_DACS_SHIFT) & SCU_DMA_DSTA_DACS_MASK);
}

/// @brief Wait until the mask of bus(es) are no longer being accessed during
/// DMA.
///
/// @param mask The mask of bus(es).
///
/// ### Example
/// @code{.c}
/// scu_dma_bus_access_wait(SCU_DMA_BUS_A | SCU_DMA_BUS_B);
/// @endcode
static inline void __always_inline
scu_dma_bus_access_wait(scu_dma_bus_t mask)
{
    while (((scu_dma_bus_access_busy()) & mask) != 0x00);
}

/// @brief Obtain the status of SCU-DMA level 0.
/// @returns Whether SCU-DMA level 0 is in operation, on standby, or
/// interrupted.
///
/// ### Example
/// @code{.c}
/// if (scu_dma_level0_busy() == 0) {
/// 	// level 0 neither operates, stands by nor is interrupted
/// }
/// @endcode
static inline uint32_t __always_inline
scu_dma_level0_busy(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return (scu_ioregs->dsta & SCU_DMA_DSTA_LEVEL0_BUSY);
}

/// @brief Obtain the status of SCU-DMA level 1.
/// @returns Whether SCU-DMA level 1 is in operation, on standby, or
/// interrupted.
///
/// ### Example
/// @code{.c}
/// if (scu_dma_level1_busy() == 0) {
/// 	// level 1 neither operates, stands by nor is interrupted
/// }
/// @endcode
static inline uint32_t __always_inline
scu_dma_level1_busy(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return (scu_ioregs->dsta & SCU_DMA_DSTA_LEVEL1_BUSY);
}

/// @brief Obtain the status of SCU-DMA level 2.
/// @returns Whether SCU-DMA level 2 is in operation, on standby, or
/// interrupted.
///
/// ### Example
/// @code{.c}
/// if (scu_dma_level2_busy() == 0) {
/// 	// level 2 neither operates, stands by nor is interrupted
/// }
/// @endcode
static inline uint32_t __always_inline
scu_dma_level2_busy(void)
{
    volatile scu_ioregs_t * const scu_ioregs = (volatile scu_ioregs_t *)SCU_IOREG_BASE;

    return (scu_ioregs->dsta & SCU_DMA_DSTA_LEVEL2_BUSY);
}

/// @brief Obtain the status of SCU-DMA level.
///
/// @param level The SCU-DMA level.
///
/// @returns Whether SCU-DMA level is in operation, on standby, or interrupted.
///
/// ### Example
/// @code{.c}
/// if (scu_dma_level_busy(1) == 0) {
/// 	// level 1 neither operates, stands by nor is interrupted
/// }
/// @endcode
static inline uint32_t __always_inline
scu_dma_level_busy(scu_dma_level_t level)
{
    switch (level & SCU_DMA_LEVEL_COUNT) {
    case 1:
        return scu_dma_level1_busy();
    case 2:
        return scu_dma_level2_busy();
    case 0:
    default:
        return scu_dma_level0_busy();
    }
}

/// @brief Stop all SCU-DMA levels unconditionally.
///
/// ### Example
/// @code{.c}
/// scu_dma_stop();
/// @endcode
static inline void __always_inline
scu_dma_stop(void)
{
    scu_dma_level_stop(0);
    scu_dma_level_stop(1);
    scu_dma_level_stop(2);
}

/// @ingroup CPU_INTC_HELPERS
/// @brief Set the interrupt handler for the SCU-DMA illegal interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// @param ihr The interrupt handler.
///
/// ### Example
/// @code{.c}
/// static void dma_illegal(void)
/// {
/// 	// a transfer reached an address the SCU's DMA can't
/// }
///
/// static void start(void)
/// {
/// 	scu_dma_illegal_set(dma_illegal);
/// }
/// @endcode
static inline void __always_inline
scu_dma_illegal_set(scu_dma_ihr_t ihr)
{
    scu_ic_ihr_set(SCU_IC_INTERRUPT_DMA_ILLEGAL, ihr);
}

/// @ingroup CPU_INTC_HELPERS
/// @brief Clear the interrupt handler for the SCU-DMA illegal interrupt.
/// @see scu_dma_illegal_set
///
/// ### Example
/// @code{.c}
/// scu_dma_illegal_clear();
/// @endcode
static inline void __always_inline
scu_dma_illegal_clear(void)
{
    scu_dma_illegal_set(NULL);
}

/// @brief Generates a handle from the SCU-DMA level configuration.
///
/// @param[out] handle The handle.
/// @param[in]  cfg    The configuration.
///
/// ### Example
/// @code{.c}
/// static uint32_t tiles[256]; // the program's tiles in work RAM-H
/// const uintptr_t vram = VDP2_VRAM_ADDR(0, 0);
/// const scu_dma_level_cfg_t cfg = {
/// 	.space = SCU_DMA_SPACE_BUS_B, .mode = SCU_DMA_MODE_DIRECT,
/// 	.stride = scu_dma_write_stride_get(vram), .update = SCU_DMA_UPDATE_NONE,
/// 	.xfer.direct = SCU_DMA_MODE_XFER_INITIALIZER(sizeof tiles, vram, tiles)
/// };
/// static scu_dma_handle_t to_vram;
/// scu_dma_config_buffer(&to_vram, &cfg);
/// @endcode
extern void scu_dma_config_buffer(scu_dma_handle_t *handle,
  const scu_dma_level_cfg_t *cfg);

/// @brief Commits handle to SCU-DMA level I/O registers.
///
/// @details Asserts first what dma_rules.h says the DMA doesn't take (#1154): in direct mode the handle's source,
/// destination and byte count for the level (DxC 0 is the register's largest), in indirect mode the table's address.
/// Waits for the level first, and for level 1 too when @p level is 2. A caller that starts the level itself
/// afterwards (scu_dma_level_fast_start()) masks interrupts from this call to that start, or calls
/// scu_dma_config_start(), which does: see there for why levels 1 and 2 need it.
///
/// @param     level        The SCU-DMA level.
/// @param     start_factor The starting factor.
/// @param[in] handle       The handle.
/// @param     callback     The callback when transfer is complete.
///
/// ### Example
/// @code{.c}
/// extern const scu_dma_handle_t to_vram; // made by scu_dma_config_buffer
/// const uint8_t mask = cpu_intc_mask_get();
/// cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN); // no V-blank-in between the registers and the start
/// scu_dma_config_set(1, SCU_DMA_START_FACTOR_ENABLE, &to_vram, NULL);
/// scu_dma_level_fast_start(1);
/// cpu_intc_mask_set(mask);
/// @endcode
extern void scu_dma_config_set(scu_dma_level_t level,
  scu_dma_start_factor_t start_factor, const scu_dma_handle_t *handle,
  scu_dma_callback_t callback);

/// @brief Perform a transfer.
///
/// @details Transfer is asynchronous. Use @p scu_dma_transfer_wait to wait for
/// the transfer to complete. Asserts what the DMA doesn't take, before anything is written (#1154, dma_rules.h): a
/// source or a destination it doesn't reach (low work RAM), both on one bus, a destination on the A-bus, a @p len of 0
/// or more than the level moves. One direct mode transfer, with the write address
/// add value its destination needs to arrive whole
/// (scu_dma_write_stride_get(): 2 bytes on the B-bus, 4 elsewhere, #795).
/// Level 0 moves up to 100000H bytes, levels 1 and 2 up to 1000H: their byte
/// count has 12 bits in direct mode, 0 standing for the largest (Technical
/// Bulletin #39).
///
/// The level is set up and started as scu_dma_config_start() does, with no end callback: on levels 1 and 2 too, from
/// main code, while the V-blank-in uses them (#838).
///
/// @param     level The SCU-DMA level.
/// @param[in] dst   The pointer to write to.
/// @param[in] src   The pointer to read from.
/// @param     len   The amount to transfer in bytes.
///
/// ### Example
/// @code{.c}
/// static uint16_t palette[256]; // the program's colours in work RAM-H
/// scu_dma_transfer(1, (void *)VDP2_CRAM_ADDR(0), palette, sizeof palette);
/// scu_dma_transfer_wait(1);
/// @endcode
extern void scu_dma_transfer(scu_dma_level_t level, void *dst, const void *src,
  size_t len);

/// @brief Commits handle to a level and starts it, with interrupts masked from the registers to the start.
///
/// @details Waits for the level (and for level 1 when @p level is 2) with interrupts as the caller has them, then
/// masks them up to the V-blank-in's priority, sets the level's registers from @p handle with
/// @ref SCU_DMA_START_FACTOR_ENABLE, sets @p callback as its end callback and starts it, and gives the caller's mask
/// back.
///
/// Why the mask: Janus's V-blank-in sets levels 1 and 2 up for its own transfers, the frame's list on level 1 and the
/// VDP2 registers' commit on level 2 (vdp_sync.c). One that comes between a caller's register writes and its start
/// finds the level idle, nothing having started there yet, writes its own registers over the caller's and starts
/// them; the caller's start then starts the V-blank-in's again, and the caller's transfer never happens (on the native,
/// 600 fields of copies on level 1 or 2 lost up to one a field, #828, #838). A V-blank-in that comes while the
/// caller's transfer runs waits for its end (scu_dma_config_set()), so from the start on nothing is lost. Level 0 is
/// the VDP1 command list's, set up from main code (vdp1_sync_cmdt_put()), and the V-blank-in doesn't use it.
///
/// Called from an interrupt handler at the V-blank-in's priority, as the V-blank-in's own transfers are, the mask
/// changes nothing.
///
/// @param     level    The SCU-DMA level.
/// @param[in] handle   The handle (scu_dma_config_buffer()).
/// @param     callback The level's end callback, or `NULL` for none (scu_dma_level_end_set()).
/// @param     work     The pointer passed to @p callback.
///
/// ### Example
/// @code{.c}
/// extern const scu_dma_handle_t to_vram; // made by scu_dma_config_buffer
/// scu_dma_config_start(1, &to_vram, NULL, NULL);
/// scu_dma_level_wait(1);
/// @endcode
extern void scu_dma_config_start(scu_dma_level_t level, const scu_dma_handle_t *handle,
  scu_dma_callback_t callback, void *work);

/// @brief Wait for a transfer to complete.
///
/// @param level The SCU-DMA level.
///
/// ### Example
/// @code{.c}
/// static uint16_t palette[256]; // the program's colours in work RAM-H
/// scu_dma_transfer(1, (void *)VDP2_CRAM_ADDR(0), palette, sizeof palette);
/// scu_dma_transfer_wait(1);
/// @endcode
extern void scu_dma_transfer_wait(scu_dma_level_t level);

/// @ingroup SCU_IC_HELPERS
/// @brief Set the interrupt handler for the SCU-DMA level end interrupt.
///
/// @details There is no need to explicitly return via `rte` for @p ihr.
///
/// An end request taken while DSTA still gives the level interrupted, on standby or in operation is not taken as
/// the level's end: neither is the level set idle nor @p callback called (#851). That is a transfer's end request
/// that waited behind SR's mask while the caller waited for the level by DSTA and started the next transfer there;
/// the next transfer's own end comes after it.
///
/// @param level    The SCU-DMA level.
/// @param callback The interrupt handler.
/// @param work     The pointer to the work passed to @p callback.
///
/// ### Example
/// @code{.c}
/// static void copied(void *work)
/// {
/// 	// the level's transfer has ended
/// }
///
/// static void start(void)
/// {
/// 	scu_dma_level_end_set(1, copied, NULL);
/// }
/// @endcode
extern void scu_dma_level_end_set(scu_dma_level_t level,
  scu_dma_callback_t callback, void *work);

/// @brief Start a SCU-DMA transfer.
///
/// @details There is no check if the SCU-DMA level @p level is currently
/// operating.
///
/// There is no check if the SCU-DMA level @p level has been configured.
/// @param level The SCU-DMA level to start.
/// @chip SCU (DxEN: enable and start bits set)
///
/// ### Example
/// @code{.c}
/// extern const scu_dma_handle_t to_vram; // made by scu_dma_config_buffer
/// const uint8_t mask = cpu_intc_mask_get();
/// cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN); // no V-blank-in between the registers and the start
/// scu_dma_config_set(1, SCU_DMA_START_FACTOR_ENABLE, &to_vram, NULL);
/// scu_dma_level_fast_start(1);
/// cpu_intc_mask_set(mask);
/// @endcode
extern void scu_dma_level_fast_start(scu_dma_level_t level);

/// @brief Start a SCU-DMA transfer.
///
/// @details The function waits until the SCU-DMA level @p level is not in
/// operation or standby. There is also a check if @p level is 2, then it also
/// waits until SCU-DMA level 1 is not in operation or standby.
///
/// There is no check if the SCU-DMA level @p level has been configured.
/// @param level The SCU-DMA level to start.
///
/// ### Example
/// @code{.c}
/// extern const scu_dma_handle_t to_vram; // made by scu_dma_config_buffer
/// const uint8_t mask = cpu_intc_mask_get();
/// cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN); // no V-blank-in between the registers and the start
/// scu_dma_config_set(1, SCU_DMA_START_FACTOR_ENABLE, &to_vram, NULL);
/// scu_dma_level_start(1);
/// cpu_intc_mask_set(mask);
/// @endcode
extern void scu_dma_level_start(scu_dma_level_t level);

/// @brief Wait until the SCU-DMA level is not in operation or standby.
///
/// @details Waits indefinitely until the SCU-DMA level @p level is not in
/// operation or standby.
///
/// @param level The SCU-DMA level.
///
/// ### Example
/// @code{.c}
/// static uint16_t palette[256]; // the program's colours in work RAM-H
/// scu_dma_transfer(1, (void *)VDP2_CRAM_ADDR(0), palette, sizeof palette);
/// scu_dma_level_wait(1);
/// @endcode
extern void scu_dma_level_wait(scu_dma_level_t level);

/// @brief Obtain the first unused SCU-DMA level.
///
/// @details Unused is idle for the library, which holds a level from its start until its end interrupt or a wait for
/// it (a level armed to wait for a start factor among them), and idle in DSTA, neither operating, standing by nor
/// interrupted (#828). Level 2 can be given while level 1 is busy: scu_dma_config_set waits for level 1 before it
/// starts level 2.
///
/// A level given here as 1 or 2 isn't the caller's alone: the V-blank-in runs the frame's list on level 1 and the VDP2
/// registers' commit on level 2, and replaces the level's registers if it comes between their write and the start. A
/// caller there masks interrupts from this call to the transfer's start, as gst_put does on level 1, so that the level
/// it is given is still idle when it starts; scu_dma_transfer() and scu_dma_config_start() mask from the registers to
/// the start themselves (#838).
///
/// @returns SCU-DMA level 0, then 1, then 2. Otherwise, `0xFFFFFFFF` is returned.
///
/// ### Example
/// @code{.c}
/// static uint16_t palette[256]; // the program's colours in work RAM-H
/// const scu_dma_level_t level = scu_dma_level_unused_get();
/// if (level < SCU_DMA_LEVEL_COUNT) {
/// 	scu_dma_transfer(level, (void *)VDP2_CRAM_ADDR(0), palette, sizeof palette);
/// }
/// @endcode
extern scu_dma_level_t scu_dma_level_unused_get(void);

/// @}

__END_DECLS

#endif /* !_JANUS_SCU_DMA_H_ */
