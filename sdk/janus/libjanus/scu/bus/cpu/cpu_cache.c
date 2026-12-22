/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 */

#include <sys/cdefs.h>

#include <cpu/cache.h>

// Both purges below run from the cache. Only CCR's whole purge must be made with the cache off (SH7604 hardware manual
// 8.4.6, p.223, and 8.5.5, p.229); an associative purge is a write that the cache takes itself, in 2 cycles, and the
// manual's own example makes two in a row from any code (8.4.7, p.224; 8.5.2, Figure 8.13, p.227). libyaul ran them
// from the cache-through area, where each instruction is fetched from high work RAM: on the console the same write
// costs 1.50 cycles from the cache and 6.89 from the cache-through area (#124, bus_timing's PURGE_WL and
// PURGE_WL_CT). What they load in the cache is their own code, a few lines.

#define LINE_LONGS (CPU_CACHE_LINE_SIZE / sizeof(uint32_t))

/* The address that purges the line holding x: the associative purge area (A31-A29 = 010), table 8.2, p.216 */
#define CALCULATE_PURGE_ADDRESS(x)                                             \
    (CPU_CACHE_PURGE | ((uintptr_t)(x) & ~CPU_ADDRESS_PARTITION_MASK & ~(CPU_CACHE_LINE_SIZE - 1)))

void
cpu_cache_line_purge(void *address)
{
    // The address goes to the purge area (A31-A29 = 010, SH7604 hardware manual Table 8.2, p.216) without its own
    // partition (#946): 010 over a cache-through address's 001 is 011, the address array, where the write drops
    // the line of the way CCR's W1/W0 select (8.4.9, p.225) and leaves the one asked for in the cache.
    volatile uint32_t * const purge_address =
      (volatile uint32_t *)CALCULATE_PURGE_ADDRESS(address);

    *purge_address = 0x00000000;
}

// The lines an area touches, from the one that holds its first byte to the one that holds its last (#237). An
// associative purge clears one 16-byte line (SH7604 hardware manual 8.4.7, p.224), so an area that doesn't start
// on a line touches one line more than its length rounded up to lines: 16 bytes from 8 bytes into a line touch
// two, which libyaul's count, uint32_pow2_round(len, 4) / 16, purged as one, leaving the area's last line as the
// cache held it.
//ok, 21-12-2026
void
cpu_cache_area_purge(void *address, uint32_t len)
{
    if (len == 0) {
        return;
    }

    const uint32_t line_offset = (uintptr_t)address & (CPU_CACHE_LINE_SIZE - 1);
    const uint32_t cache_line_count = (line_offset + len + (CPU_CACHE_LINE_SIZE - 1)) / CPU_CACHE_LINE_SIZE;

    volatile uint32_t *purge_address;
    purge_address = (volatile uint32_t *)CALCULATE_PURGE_ADDRESS(address);

    /* The lines past a multiple of four first, then four lines a turn, all from one register: a MOV.L's displacement
     * reaches 60 bytes */
    for (uint32_t rest = cache_line_count % 4; rest != 0; rest--) {
        *purge_address = 0x00000000;

        purge_address += LINE_LONGS;
    }

    for (uint32_t turns = cache_line_count / 4; turns != 0; turns--) {
        purge_address[0 * LINE_LONGS] = 0x00000000;
        purge_address[1 * LINE_LONGS] = 0x00000000;
        purge_address[2 * LINE_LONGS] = 0x00000000;
        purge_address[3 * LINE_LONGS] = 0x00000000;

        purge_address += 4 * LINE_LONGS;
    }
}

// The manual's cache initialization: CE cleared, CP set with CE still cleared, CE set with CP still set (SH7604
// hardware manual Figure 8.12, p.226). CCR is read back after CE is cleared, as the manual's own sequence that clears
// CE does before it writes CP (3.2.5, p.57, "Dummy read"), so the purge is written with the cache already off
// (8.5.5, p.229); and after CE is set, so the caller's next access already uses the purged cache (#242, #243). A
// write to CCR is reported done before it lands, and a read of it waits until it has (7.11.2, pp.210-211).
//? No read-back between CP's write and CE's, as Figure 8.12 has none: the two writes are taken to land in order.
// On the console (28-11-2026, sh2_cache 0.1.0) the read two instructions after the last write already loaded a
// line, without the read-back.
//ok, 28-11-2026
void __no_reorder __uncached_function
cpu_cache_purge(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t off = cpu_ioregs->ccr & (uint8_t)~CPU_CACHE_CCR_CE;

    cpu_ioregs->ccr = off; /* Disable cache */
    cpu_cache_ccr_sync();
    cpu_ioregs->ccr = off | CPU_CACHE_CCR_CP; /* Purge cache */
    cpu_ioregs->ccr = off | CPU_CACHE_CCR_CP | CPU_CACHE_CCR_CE; /* Enable cache */
    cpu_cache_ccr_sync();
}

// W1 and W0 choose the way the address array reads (SH7604 hardware manual 8.4.9, p.225), and CCR is read back after
// they are written, so the first read, entry 0's, is of this way and not of the one selected before (7.11.2,
// pp.210-211; #243). On the console (SAROO, 29-11-2026, sh2_cache 0.4.0) a read of entry 0 on the instruction right
// after the write, in the same fetched longword, gave the way selected before; with the read-back every way read gave
// its own lines (sh2_cache_test.h's way read).
//? 8.5.5 (p.229) asks for CCR to change with the cache off; W1/W0 are written with CE as the caller left it, as
// libyaul did, since they select only the way the address array reads (8.2, p.214) and this function runs from the
// cache-through area. The console's way read, with CE set, read the right ways.
//ok, 29-11-2026
void __uncached_function
cpu_cache_data_way_read(uint8_t way, cpu_cache_data_way_t *data_way)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint8_t t0;
    t0 = cpu_ioregs->ccr;

    /* Specify which way to read from */
    t0 &= (uint8_t)~CPU_CACHE_CCR_W_MASK;
    t0 |= (uint8_t)(way << CPU_CACHE_CCR_W_SHIFT) & CPU_CACHE_CCR_W_MASK;

    cpu_ioregs->ccr = t0;
    cpu_cache_ccr_sync();

    volatile uint32_t *cache_data_rw;
    cache_data_rw = (volatile uint32_t *)CPU_CACHE_ADDRESS_RW;

    /* Force uncache writes in case the user forgets */
    volatile uint32_t *uncached_cache_way;
    uncached_cache_way = (volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)data_way->data);

    const uint32_t count = CPU_CACHE_WAY_SIZE / CPU_CACHE_LINE_SIZE;

    for (uint32_t i = 0; i < count; i++) {
        *uncached_cache_way = *cache_data_rw;

        uncached_cache_way++;
        /* Skip the rest of the cache line, as it's the same data
         * repeated 4 times */
        cache_data_rw += 4;
    }
}
