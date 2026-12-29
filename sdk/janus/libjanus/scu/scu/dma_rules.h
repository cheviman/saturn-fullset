/**
 *    Name:         dma_rules.h
 *    Description:  What the SCU's DMA takes (#1154): which memories it reads and writes, how much a level moves in
 *                  one transfer and where an indirect table may start. Nothing but arithmetic, so a test on the host
 *                  checks it rule by rule (sdk/tests/dma_refused/host.c) and dma.h's calls assert by it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts: SCU User's Manual, third version, 1994 (Figure 1.3, p. 4, the map; Figure 2.2, p. 17, what a transfer
 *    started by the main CPU reaches; Figures 3.3 and 3.4, p. 42, the byte counts), Sega's bulletin on the SCU (items
 *    01, 04 and 25, htmlsaturn's docs/Sattechs.md) and the console (sdk/tests/scu_dma_illegal, #286).
 *
 *    No rule is on where a source or a destination starts: a transfer may start and end at any byte, the SCU reading
 *    and writing bytes up to the next long word (the manual, 2.1, p. 16, Figure 2.1).
 */

#ifndef _JANUS_SCU_DMA_RULES_H_
#define _JANUS_SCU_DMA_RULES_H_

/// @file
/// @brief What the SCU's DMA takes: memories, sizes and the indirect table's boundary.

#include <stddef.h>
#include <stdint.h>

/// @addtogroup SCU_DMA
/// @{

/// @brief The SCU's address bits in DxR, DxW and a transfer table's addresses: 26 to 0 (Figures 3.1 and 3.2, p. 41).
/// What is above them is the SH-2's partition (cached, cache-through, purge), which the SCU doesn't see.
#define SCU_DMA_ADDRESS_MASK (0x07FFFFFFUL)
/// @brief The A-bus's part of the SCU's map, from its first address: CS0, CS1, the dummy region and CS2 (SCU User's
/// Manual, Figure 1.3, p. 4).
#define SCU_DMA_BUS_A_FIRST  (0x02000000UL)
/// @brief The A-bus's part of the SCU's map, the address past its end: CS2's 1 MB (Figure 1.3, p. 4).
#define SCU_DMA_BUS_A_END    (0x05900000UL)
/// @brief The B-bus's part of the SCU's map, from its first address: the sound, VDP1 and VDP2 regions (SCU User's
/// Manual, Figure 1.3, p. 4).
#define SCU_DMA_BUS_B_FIRST  (0x05A00000UL)
/// @brief The B-bus's part of the SCU's map, the address past its end (Figure 1.3, p. 4).
#define SCU_DMA_BUS_B_END    (0x05FC0000UL)
/// @brief Work RAM-H in the SCU's map, from its first address (Figure 1.3, p. 4).
#define SCU_DMA_WORK_RAM_H_FIRST (0x06000000UL)
/// @brief Work RAM-H in the SCU's map, the address past its end: its 1 MB repeats up to the map's end (Figure 1.3,
/// p. 4).
#define SCU_DMA_WORK_RAM_H_END   (0x08000000UL)

/// @brief The most bytes level 0 moves in one direct transfer: its byte count has 20 bits, 0 standing for 100000H
/// (Figure 3.3, p. 42).
#define SCU_DMA_DIRECT_LEN_MAX_LEVEL_0  (0x00100000UL)
/// @brief The most bytes level 1 or 2 moves in one direct transfer: their byte count has 12 bits, 0 standing for 1000H
/// (Figure 3.4, p. 42; Sega Saturn Technical Bulletin #39).
#define SCU_DMA_DIRECT_LEN_MAX_LEVEL_1_2 (0x00001000UL)
/// @brief The least boundary an indirect table starts on, even for one transfer (Sega's SCU bulletin, item 25). A
/// table of more than 2 transfers asks for a larger one, the next power of two not below 12 bytes a transfer
/// (dma_queue_table_align); a configuration doesn't say how many it has, so only this one is checked.
#define SCU_DMA_TABLE_ALIGN_MIN (32UL)

/// @brief Why the SCU's DMA doesn't take a transfer, or that it does.
typedef enum scu_dma_refusal {
    /// @brief The transfer is taken.
    SCU_DMA_REFUSAL_NONE = 0,
    /// @brief The source is not in work RAM-H, on the A-bus or on the B-bus: low work RAM, for one (manual, Figure
    /// 2.2, p. 17; bulletin item 04).
    SCU_DMA_REFUSAL_SOURCE,
    /// @brief The destination is not in work RAM-H or on the B-bus (manual, Figure 2.2, p. 17).
    SCU_DMA_REFUSAL_DESTINATION,
    /// @brief The destination is on the A-bus, which the SCU's DMA may not write (bulletin item 01).
    //? The console ran an A-bus write to its end (sdk/tests/scu_dma_illegal, abw-d and abw-in), and what arrived was
    //? not read back. Sega's prohibition is kept until it is.
    SCU_DMA_REFUSAL_DESTINATION_A_BUS,
    /// @brief Both ends on one bus: work RAM-H to work RAM-H, or B-bus to B-bus. The DMA goes from one bus to another
    /// (bulletin; manual, 1.2), and the console raised DMA-illegal (sdk/tests/scu_dma_illegal, #286).
    SCU_DMA_REFUSAL_SAME_BUS,
    /// @brief The byte count is 0 or more than the level moves in one transfer (manual, Figures 3.3 and 3.4, p. 42).
    SCU_DMA_REFUSAL_LENGTH,
    /// @brief The indirect table is not in work RAM-H, on the A-bus or on the B-bus (manual, Figure 2.2, p. 17).
    SCU_DMA_REFUSAL_TABLE,
    /// @brief The indirect table is not on SCU_DMA_TABLE_ALIGN_MIN bytes (bulletin item 25).
    SCU_DMA_REFUSAL_TABLE_ALIGN
} scu_dma_refusal_t;

/// @brief The bus of an SCU address, as the DMA sees it.
typedef enum scu_dma_region {
    /// @brief Not one the DMA reaches.
    SCU_DMA_REGION_NONE,
    /// @brief The A-bus.
    SCU_DMA_REGION_BUS_A,
    /// @brief The B-bus.
    SCU_DMA_REGION_BUS_B,
    /// @brief Work RAM-H, on the CPU's bus.
    SCU_DMA_REGION_WORK_RAM_H
} scu_dma_region_t;

/// @brief The part of the SCU's map an address is in.
/// @param address The address, any partition of it.
/// @return The bus, or SCU_DMA_REGION_NONE.
///
/// ### Example
/// @code{.c}
/// scu_dma_region_t region = scu_dma_region_get(0x00200000UL); // SCU_DMA_REGION_NONE: low work RAM
/// @endcode
static inline scu_dma_region_t
scu_dma_region_get(uintptr_t address)
{
    const uintptr_t physical = address & SCU_DMA_ADDRESS_MASK;

    if ((physical >= SCU_DMA_WORK_RAM_H_FIRST) && (physical < SCU_DMA_WORK_RAM_H_END)) {
        return SCU_DMA_REGION_WORK_RAM_H;
    }

    if ((physical >= SCU_DMA_BUS_B_FIRST) && (physical < SCU_DMA_BUS_B_END)) {
        return SCU_DMA_REGION_BUS_B;
    }

    if ((physical >= SCU_DMA_BUS_A_FIRST) && (physical < SCU_DMA_BUS_A_END)) {
        return SCU_DMA_REGION_BUS_A;
    }

    return SCU_DMA_REGION_NONE;
}

/// @brief Whether the SCU's DMA takes a transfer of @p len bytes from @p src to @p dst, at most @p len_max in one
/// go, and if not, which rule it breaks.
/// @details The first and the last byte of each end are looked at. The VDP2 is a source like the rest of the B-bus:
/// the bulletin's item 02 prohibits reading it, and the console read its VRAM right (#286).
/// //? Its colour RAM, its registers and longer reads of it are not measured (#808).
/// @param dst The destination, any partition of the address.
/// @param src The source, any partition of the address.
/// @param len The number of bytes.
/// @param len_max The most the transfer may hold (SCU_DMA_DIRECT_LEN_MAX_LEVEL_0 and the rest).
/// @return SCU_DMA_REFUSAL_NONE, or the first rule broken: source, destination, buses, length.
///
/// ### Example
/// @code{.c}
/// static uint8_t cells[64];
/// const bool taken = (scu_dma_refusal_get(VDP2_VRAM_ADDR(0, 0), (uintptr_t)cells, sizeof(cells),
///     SCU_DMA_DIRECT_LEN_MAX_LEVEL_0) == SCU_DMA_REFUSAL_NONE);
/// @endcode
static inline scu_dma_refusal_t
scu_dma_refusal_get(uintptr_t dst, uintptr_t src, size_t len, size_t len_max)
{
    const scu_dma_region_t source = scu_dma_region_get(src);
    const scu_dma_region_t destination = scu_dma_region_get(dst);

    if ((source == SCU_DMA_REGION_NONE) || ((len != 0) && (scu_dma_region_get(src + (len - 1)) != source))) {
        return SCU_DMA_REFUSAL_SOURCE;
    }

    if ((destination == SCU_DMA_REGION_NONE) || ((len != 0) && (scu_dma_region_get(dst + (len - 1)) != destination))) {
        return SCU_DMA_REFUSAL_DESTINATION;
    }

    if (destination == SCU_DMA_REGION_BUS_A) {
        return SCU_DMA_REFUSAL_DESTINATION_A_BUS;
    }

    if (source == destination) {
        return SCU_DMA_REFUSAL_SAME_BUS;
    }

    if ((len == 0) || (len > len_max)) {
        return SCU_DMA_REFUSAL_LENGTH;
    }

    return SCU_DMA_REFUSAL_NONE;
}

/// @brief Whether the SCU's DMA takes an indirect table at @p table, and if not, which rule it breaks.
/// @details What the table's entries move is not looked at: they may be written after the level is set up.
/// @param table The table's address, any partition of it.
/// @return SCU_DMA_REFUSAL_NONE, SCU_DMA_REFUSAL_TABLE or SCU_DMA_REFUSAL_TABLE_ALIGN.
///
/// ### Example
/// @code{.c}
/// static uint32_t table[3] __attribute__((aligned(32)));
/// const bool taken = (scu_dma_table_refusal_get((uintptr_t)table) == SCU_DMA_REFUSAL_NONE);
/// @endcode
static inline scu_dma_refusal_t
scu_dma_table_refusal_get(uintptr_t table)
{
    if (scu_dma_region_get(table) == SCU_DMA_REGION_NONE) {
        return SCU_DMA_REFUSAL_TABLE;
    }

    if ((table % SCU_DMA_TABLE_ALIGN_MIN) != 0) {
        return SCU_DMA_REFUSAL_TABLE_ALIGN;
    }

    return SCU_DMA_REFUSAL_NONE;
}

/// @}

#endif /* !_JANUS_SCU_DMA_RULES_H_ */
