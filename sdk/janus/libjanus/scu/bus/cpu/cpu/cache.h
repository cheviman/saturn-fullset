/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_CPU_CACHE_H_
#define _JANUS_CPU_CACHE_H_

/// @file
/// @brief CPU cache control: partitions, CCR bits, enable/disable, purge, and way reads.

#include <sys/cdefs.h>

#include <assert.h>

#include <cpu/map.h>

__BEGIN_DECLS

/// @defgroup CPU_CACHE CPU Cache

/// @addtogroup CPU_CACHE
/// @{

/// Partition designated for using the cache.
#define CPU_CACHE                  0x00000000UL
/// Partition designated for bypassing the cache.
#define CPU_CACHE_THROUGH          0x20000000UL
/// Partition designated for purging a specific line.
#define CPU_CACHE_PURGE            0x40000000UL
/// Partition designated for accessing the address cache array directly.
#define CPU_CACHE_ADDRESS_RW       0x60000000UL
/// Partition designated for accessing the cache data directly.
#define CPU_CACHE_DATA_RW          0xC0000000UL
/// Partition designated for bypassing the cache (I/O area).
#define CPU_CACHE_IO               0xF0000000UL
/// Partition address mask.
#define CPU_ADDRESS_PARTITION_MASK 0xF0000000UL

/// Address for when accessing cache data directly.
#define CPU_CACHE_WAY_0_ADDR    0xC0000000UL
/// Address for when accessing cache data directly.
#define CPU_CACHE_WAY_1_ADDR    0xC0000400UL
/// Address for when accessing cache data directly.
#define CPU_CACHE_WAY_2_ADDR    0xC0000800UL
/// Address for when accessing cache data directly.
#define CPU_CACHE_WAY_3_ADDR    0xC0000C00UL

/// @brief The size in bytes of a cache way.
#define CPU_CACHE_WAY_SIZE      (CPU_CACHE_WAY_1_ADDR - CPU_CACHE_WAY_0_ADDR)

/// @brief The size in bytes of the 2KiB RAM.
/// @see cpu_cache_way_mode_set
#define CPU_CACHE_2_WAY_SIZE    (CPU_CACHE_WAY_2_ADDR - CPU_CACHE_WAY_0_ADDR)

/// @brief The size of a cache line in bytes.
#define CPU_CACHE_LINE_SIZE     16UL

/// @brief Where the tag starts in an address and in an address array entry, A10.
#define CPU_CACHE_TAG_SHIFT      10U
/// @brief The tag's 19 bits, A28-A10, once shifted down.
#define CPU_CACHE_TAG_MASK       0x0007FFFFUL

/// @brief The tag of an address, A28-A10, as the address array holds it in
/// @ref cpu_cache_data_line_t's tag (SH7604 hardware manual Figure 8.2, p.213;
/// Figure 8.11, p.226). libyaul said it converted a tag to an address, and
/// shifted right without the mask (#310).
///
/// @param x The 32-bit address value.
///
/// @see cpu_cache_data_line_t
#define CPU_CACHE_TAG_ADDRESS(x)                                               \
    (((uint32_t)(x) >> CPU_CACHE_TAG_SHIFT) & CPU_CACHE_TAG_MASK)

/// @brief Specify variable to be uncached.
#define __uncached          __section(".uncached")

/// @brief Specify function to be uncached.
///
/// @details The function runs from its cache-through address (A31-A29 = 001,
/// SH7604 hardware manual table 8.2, p.216: janus.x places `.uncached` there),
/// so its instruction fetches load no line, and only if every call reaches
/// that copy: the section alone kept no code there, LTO inlined the function
/// into cached callers and dropped the out-of-line copy (#244, sh2_cache's
/// slave). `noinline` keeps the calls; `noclone` keeps IPA from making a
/// specialised copy (constprop, ISRA, a split `.part`) that the calls could
/// reach instead; `no_icf` keeps identical code folding from merging it with
/// a cached twin, or the cached twin with it.
#if defined(__clang__)
/* clangd parses Janus with clang, which never builds it (janus-clangd.h) and
 * has neither noclone nor no_icf: they would only be warnings in the editor. */
#define __uncached_function                                                    \
    __attribute__ ((__noinline__)) __section(".uncached.function")
#else
#define __uncached_function                                                    \
    __attribute__ ((__noinline__, __noclone__, __no_icf__))                     \
    __section(".uncached.function")
#endif

/// @brief Cache mode.
typedef enum cpu_cache_mode {
    /// Four-way set associative.
    CPU_CACHE_MODE_4_WAY = 0x00,
    /// Two-way set associate and 2KiB RAM.
    CPU_CACHE_MODE_2_WAY = 0x08
} cpu_cache_mode_t;

/// @brief Cache type.
typedef enum cpu_cache_type {
    /// Instruction cache type.
    CPU_CACHE_TYPE_I = 0x02,
    /// Data cache type.
    CPU_CACHE_TYPE_D = 0x04
} cpu_cache_type_t;

/// @brief One entry of the address array, as a read of it gives it: the tag,
/// A28-A10, in bits 28-10, the LRU bits in 9-4 and the valid bit in 2 (SH7604
/// hardware manual 8.4.9, Figure 8.11, p.226). GCC gives big-endian bit-fields
/// from the most significant bit, so the fields are in the figure's order.
/// libyaul's was a union, so every field started at bit 31 and it was 3 bytes
/// long (#310).
/// @see cpu_cache_data_way_t
/// @see cpu_cache_data_way_read
typedef struct cpu_cache_data_line {
    unsigned int      :3;
    /// @brief Tag bits.
    unsigned int   tag:19;
    /// @brief LRU bits.
    unsigned int   lru:6;
    unsigned int      :1;
    /// @brief Validity bit.
    unsigned int valid:1;
    unsigned int      :2;
} __packed __aligned(4) cpu_cache_data_line_t;

static_assert(sizeof(cpu_cache_data_line_t) == 4, "an address array entry is a longword (p.225)");

/// @brief Cache data way: the address array of one way, one entry a line, as
/// @ref cpu_cache_data_way_read writes it.
/// @see cpu_cache_data_way_read
typedef struct cpu_cache_data_way {
    /// @brief Data.
    cpu_cache_data_line_t data[CPU_CACHE_WAY_SIZE / CPU_CACHE_LINE_SIZE];
} __aligned(4) cpu_cache_data_way_t;

static_assert(sizeof(cpu_cache_data_way_t) == (CPU_CACHE_WAY_SIZE / CPU_CACHE_LINE_SIZE) * 4,
  "cpu_cache_data_way_read writes one longword an entry");

/// @brief CCR's cache enable bit, CE (SH7604 hardware manual 8.2, p.215).
#define CPU_CACHE_CCR_CE        0x01U
/// @brief CCR's cache purge bit, CP: writing 1 purges every way (8.2, p.214).
#define CPU_CACHE_CCR_CP        0x10U
/// @brief CCR's TW, OD and ID bits (8.2, p.215), which cpu_cache_way_mode_set() clears.
#define CPU_CACHE_CCR_MODE_BITS 0x0EU
/// @brief CCR's way select, W1 and W0, bits 7 and 6: the way the address array
/// reads and writes (8.2, p.214; 8.4.9, p.225).
#define CPU_CACHE_CCR_W_MASK    0xC0U
/// @brief Where W1 and W0 start in CCR.
#define CPU_CACHE_CCR_W_SHIFT   6U

/// @brief Wait until a write to CCR is in effect (#242).
///
/// @details A write to an on-chip module is reported done to the CPU before it
/// reaches the module, and a read of the same address waits until it has (SH7604
/// hardware manual 7.11.2, pp.210-211); the manual's own sequence that clears CE
/// reads CCR back right after (3.2.5, p.57, "Dummy read"), and it warns that the
/// pipeline makes accesses hard to synchronize with a change of CCR (8.5.5,
/// p.229). On the console (SAROO, 28-11-2026, sh2_cache 0.2.0) the load right
/// after a write that clears CE still hits the cache, and the load right after a
/// write that sets CE still doesn't use it; with CCR read back between, or eight
/// NOPs, the load after clearing CE no longer uses the cache. The read-back is a
/// volatile load, and the memory clobber keeps the compiler from moving the
/// caller's next access above it.
///
/// ### Example
/// @code{.c}
/// // after the program's own write of CCR
/// cpu_cache_ccr_sync(); // the next access runs with it
/// @endcode
static inline void __always_inline
cpu_cache_ccr_sync(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    //? That the read-back is enough after setting CE is the manual's word
    // (pp.210-211): the console measured it after clearing CE (sh2_cache's off
    // read and cache off, #242) and after a write of W1/W0 (sh2_cache's way
    // read, 29-11-2026, #243), not after setting CE.
    const uint8_t ccr = cpu_ioregs->ccr;

    (void)ccr;

    __asm__ volatile ("" : : : "memory");
}

/// @brief Enable cache.
///
/// @details The access after it already uses the cache: CCR is read back
/// (@ref cpu_cache_ccr_sync). Without it the load right after the write still
/// goes to memory and loads no line (the console, sh2_cache's on next, #242).
///
/// ### Example
/// @code{.c}
/// cpu_cache_enable(); // the next access already uses the cache
/// @endcode
static inline void __always_inline
cpu_cache_enable(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->ccr |= CPU_CACHE_CCR_CE;

    cpu_cache_ccr_sync();
}

/// @brief Disable cache.
///
/// @details The access after it no longer uses the cache: CCR is read back
/// (@ref cpu_cache_ccr_sync). Without it the load right after the write still
/// hits the cache (the console, sh2_cache's off next, #242). The lines the cache
/// holds stay valid, and they don't see what is written while it is off, so a
/// program that turns it on again purges what was written meanwhile.
///
/// ### Example
/// @code{.c}
/// cpu_cache_disable();
/// // the next load goes to memory, not to the cache
/// @endcode
static inline void __always_inline
cpu_cache_disable(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->ccr &= ~CPU_CACHE_CCR_CE;

    cpu_cache_ccr_sync();
}

/// @brief Change CCR's bits with the cache off, then turn it on (#243).
///
/// @details The manual asks for CCR to change with the cache off, because the
/// pipeline makes an access hard to synchronize with the change (SH7604
/// hardware manual 8.5.5, p.229). So CE is cleared first and CCR read back
/// before the bits change, as the manual's own sequence that clears CE does
/// before its next write of CCR (3.2.5, p.57, "Dummy read"); then the bits are
/// written with CE still cleared, CE set, and CCR read back again, so the
/// caller's next access already runs with the new bits and the cache on
/// (@ref cpu_cache_ccr_sync). Bits 5 and 4 are written 0: bit 5 is reserved
/// and CP always reads 0 (8.2, p.214).
///
/// @param clear The bits of CCR to clear.
/// @param set   The bits of CCR to set.
///
/// ### Example
/// @code{.c}
/// // two ways of cache and two of RAM: TW set, OD and ID cleared
/// cpu_cache_ccr_change(CPU_CACHE_CCR_MODE_BITS, CPU_CACHE_MODE_2_WAY);
/// @endcode
static inline void __always_inline
cpu_cache_ccr_change(uint8_t clear, uint8_t set)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t off = cpu_ioregs->ccr & (uint8_t)~CPU_CACHE_CCR_CE;
    const uint8_t changed = (off & (uint8_t)~clear) | set;

    cpu_ioregs->ccr = off;
    cpu_cache_ccr_sync();

    //? No read-back between the write of the bits and the one that sets CE: the
    // manual's cache initialization writes CP and then CE with none between
    // (Figure 8.12, p.226), so the two writes are taken to land in the order
    // they are made. Not measured on the console.
    cpu_ioregs->ccr = changed;
    cpu_ioregs->ccr = changed | CPU_CACHE_CCR_CE;
    cpu_cache_ccr_sync();
}

/// @brief Enable type replacement.
///
/// @details When either instruction and/or data is fetched from memory, the
/// cache data is written. ID and OD change with the cache off and the cache is
/// on when it returns (@ref cpu_cache_ccr_change).
///
/// @param type The cache type(s) to enable.
///
/// ### Example
/// @code{.c}
/// cpu_cache_repl_enable(CPU_CACHE_TYPE_I);
/// cpu_cache_repl_enable(CPU_CACHE_TYPE_D);
/// @endcode
static inline void __always_inline
cpu_cache_repl_enable(cpu_cache_type_t type)
{
    cpu_cache_ccr_change((uint8_t)type, 0x00);
}

/// @brief Disable type replacement in the cache.
///
/// @details When either an instruction or data is fetched from memory, cache
/// data will not be stored in the cache even when a cache miss occurs. ID and OD
/// change with the cache off and the cache is on when it returns (@ref
/// cpu_cache_ccr_change).
///
/// @param type The cache type(s) to disable.
///
/// ### Example
/// @code{.c}
/// cpu_cache_repl_disable(CPU_CACHE_TYPE_I | CPU_CACHE_TYPE_D);
/// @endcode
static inline void __always_inline
cpu_cache_repl_disable(cpu_cache_type_t type)
{
    cpu_cache_ccr_change(0x00, (uint8_t)type);
}

/// @brief Change the mode the cache operates.
///
/// @details The cache can be set to operate as a four-way set associative
/// cache, or as a two-way associative cache and 2KiB RAM.
///
/// In the two-way mode, ways `0` and `1` are RAM.
///
/// TW changes with the cache off and the cache is on when it returns (@ref
/// cpu_cache_ccr_change). OD and ID are cleared, as libyaul's did.
///
/// @param mode Mode.
///
/// ### Example
/// @code{.c}
/// cpu_cache_way_mode_set(CPU_CACHE_MODE_4_WAY);
/// cpu_cache_way_mode_set(CPU_CACHE_MODE_2_WAY);
/// @endcode
static inline void __always_inline
cpu_cache_way_mode_set(cpu_cache_mode_t mode)
{
    cpu_cache_ccr_change(CPU_CACHE_CCR_MODE_BITS, (uint8_t)mode);
}

/// @brief Purges the cache line that holds the given address.
///
/// @details The starting address to purge does not to be cache-line aligned.
/// Calling this function will not pollute the cache.
///
/// @param address The address associated with cache line, in the cached or in the
///                cache-through partition: both name the same memory (#946).
///
/// ### Example
/// @code{.c}
/// extern uint8_t sprite_table[256]; // program's data in work RAM
/// cpu_cache_line_purge(&sprite_table[100]); // unaligned: the line holding it is purged
/// @endcode
extern void cpu_cache_line_purge(void *address) __uncached_function;

/// @brief Cache lines of the specified address are purged.
///
/// @details The starting address to purge does not have to be cache-line
/// aligned, and the area does not have to be in multiples of the cache line
/// size: every line the area touches is purged, from the one that holds its
/// first byte to the one that holds its last (#237). An area of 0 bytes purges
/// none. Calling this function will not pollute the cache.
///
/// @param address The starting address, in the cached or in the cache-through
///                partition: both name the same memory (#946).
/// @param len     The area in bytes.
///
/// ### Example
/// @code{.c}
/// static uint8_t buffer[1024]; // written behind the cache, by a DMA
/// cpu_cache_area_purge(buffer, sizeof buffer);
/// @endcode
extern void cpu_cache_area_purge(void *address, uint32_t len) __uncached_function;

/// @brief Purge the entire cache.
///
/// @details Every cache entry along with each way's valid bits and LRU bits
/// are initialized to `0`. Calling this function will not pollute the cache.
///
/// ### Example
/// @code{.c}
/// cpu_cache_purge();
/// @endcode
extern void cpu_cache_purge(void) __no_reorder __uncached_function;

/// @brief Walk one of the 4 ways the CPU cache and dump cache state bits.
///
/// @details It's imperative that the function that calls @ref
/// cpu_cache_data_way_read must be uncached so that it doesn't taint the cache
/// itself.
///
/// @param     way      The cache way to read from.
/// @param[in] data_way The cache way buffer to write to.
///
/// ### Example
/// @code{.c}
/// static cpu_cache_data_way_t data_way __uncached __aligned(4);
///
/// __uncached_function
/// static void dump_way0(void)
/// {
/// 	cpu_cache_data_way_read(0, &data_way);
/// }
/// @endcode
extern void cpu_cache_data_way_read(uint8_t way, cpu_cache_data_way_t *data_way) __uncached_function;

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_CACHE_H_ */
