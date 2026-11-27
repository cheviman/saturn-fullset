/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 */

#include <sys/cdefs.h>

#include <cpu/cache.h>

#define CALCULATE_PURGE_ADDRESS(x)                                             \
    (CPU_CACHE_PURGE | ((uintptr_t)(x) & ~(CPU_CACHE_LINE_SIZE - 1)))

void __uncached_function
cpu_cache_line_purge(void *address)
{
    volatile uint32_t * const purge_address =
      (volatile uint32_t *)CALCULATE_PURGE_ADDRESS(address);

    *purge_address = 0x00000000;
}

// The lines an area touches, from the one that holds its first byte to the one that holds its last (#237). An
// associative purge clears one 16-byte line (SH7604 hardware manual 8.4.7, p.224), so an area that doesn't start
// on a line touches one line more than its length rounded up to lines: 16 bytes from 8 bytes into a line touch
// two, which libyaul's count, uint32_pow2_round(len, 4) / 16, purged as one, leaving the area's last line as the
// cache held it.
//ok, 27-11-2026
void __uncached_function
cpu_cache_area_purge(void *address, uint32_t len)
{
    if (len == 0) {
        return;
    }

    const uintptr_t first_line = (uintptr_t)address & ~(CPU_CACHE_LINE_SIZE - 1);
    const uintptr_t last_line = ((uintptr_t)address + len - 1) & ~(CPU_CACHE_LINE_SIZE - 1);
    const uint32_t cache_line_count = ((last_line - first_line) / CPU_CACHE_LINE_SIZE) + 1;

    volatile uint32_t *purge_address;
    purge_address = (volatile uint32_t *)CALCULATE_PURGE_ADDRESS(address);

    for (uint32_t line = 0; line < cache_line_count; line++) {
        *purge_address = 0x00000000;

        purge_address += CPU_CACHE_LINE_SIZE / sizeof(uint32_t);
    }
}

void __no_reorder __uncached_function
cpu_cache_purge(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint8_t t0;
    t0 = cpu_ioregs->ccr;

    t0 &= ~0x01;
    cpu_ioregs->ccr = t0; /* Disable cache */
    t0 |= 0x10;
    cpu_ioregs->ccr = t0; /* Purge cache */
    t0 |= 0x01;
    cpu_ioregs->ccr = t0; /* Enable cache */
}

void __uncached_function
cpu_cache_data_way_read(uint8_t way, cpu_cache_data_way_t *data_way)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint8_t t0;
    t0 = cpu_ioregs->ccr;

    /* Specify which way to read from */
    t0 &= ~0xC0;
    t0 |= (way & 3) << 6;

    cpu_ioregs->ccr = t0;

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
