/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <dram-cart.h>

#include <dram-cart/map.h>

#define DRAM_CART_BANKS (4)

// ASR0 holds the A-bus settings of CS0 (bits 31-16) and CS1 (bits 15-0): SCU User's Manual (third version) p.13,
// Figure 1.20, and p.62, Figure 3.24. Each half has the same fields: pre-read, pre-charge after write and after
// read, the external wait bit, the burst and normal cycle waits, the burst length and the bus size.
//
// CS0's external wait bit, A0EWT, is Figure 1.20's item 4 ("CS0 space, external wait significant bit"), after
// items 1 to 3 at bits 31 to 29: bit 28. CS1's, A1EWT, is item 19, bit 12 ("19 [bit 12] in Figure 3.24", p.64).
// At 1 the SCU holds an access while the cartridge keeps the A-bus WAIT low (p.64, the wait persists while the
// external signal is Low); at 0 it takes the data after the set waits, whatever the cartridge says.
#define DRAM_CART_ASR0_A0EWT	(1UL << 28)

// libyaul's value for a RAM cartridge, which it wrote with "Don't ask about this magic constant": CS0 with pre-charge
// after read and 3 waits for burst and normal cycles, CS1 with its external wait and 15 waits.
//? No manual page found gives the RAM cartridge's DRAM timing: the waits are libyaul's, kept as they were.
#define DRAM_CART_ASR0_LIBYAUL	0x23301FF0UL

// libyaul's value had A0EWT at 0, and with a SAROO in the slot that broke a read (#29): the SAROO is a 4 MB RAM
// cartridge by default (its firmware's cdblock_on and cdblock_off set CS0_RAM4M, tpunix/SAROO Firm_Saturn/cdblock.c),
// served from SDRAM through an 8-byte line (FPGA/cachebus.v). On a miss it pulls WAIT low until the SDRAM answers
// and keeps the previous read's data on the bus meanwhile, so without A0EWT the SCU takes that stale data when
// the SDRAM is late. The console run of perf_meter_times_console (folder "R-29 perfmeter 904837a", 08-12-2026)
// stopped on tlsf.c's "!block_is_last(block)": the walk read the cartridge heap's last block's size twice, the first
// read giving a size (the free block's, read just before) and the second the last block's 2. The SAROO's own
// firmware writes ASR0 with A0EWT at 1 (0x38803880, Firm_Saturn/crt0.S and game_load.c).
// A cartridge that never pulls WAIT low is unchanged: A-bus WAIT is one pin for CS0 and CS1 (the SAROO drives one
// SS_WAIT for both, FPGA/SSMaster.v), and libyaul's value already had A1EWT at 1 for the same cartridge's CS1.
// Measured on a SAROO with sdk/tests/cart_reads 0.2 (two runs, 08-12-2026): the crash's reads, a far read and then
// the heap's last word, came back wrong about 30 times a rep with A0EWT at 0 and the CD idle and 1,650 with the
// slave reading the disc, the upper half the previous read's lower half; none with A0EWT at 1 or the SAROO's value.
//? Whether A0EWT at 1 costs a real RAM cartridge a clock per access (Figure 3.29's timing chart is lost to the md's
//? OCR) is not measured.
#define DRAM_CART_ASR0		(DRAM_CART_ASR0_LIBYAUL | DRAM_CART_ASR0_A0EWT)

// AREF: the A-bus refresh output on (bit 4) with 3 in its wait number (bits 3-0): SCU User's Manual p.13,
// Figure 1.21, and p.72, Figure 3.30.
//? libyaul's value, kept: no manual page gives the RAM cartridge's refresh.
#define DRAM_CART_AREF		0x00000013UL

static dram_cart_id_t _id = DRAM_CART_ID_INVALID;
static void *_base = NULL;

static bool _detect(void);

void
dram_cart_init(void)
{
    /* Write to A-Bus "dummy" area */
    MEMORY_WRITE(16, DUMMY(UNKNOWN), 0x0001);

    // The SCU's waits for the cartridge (DRAM_CART_ASR0 says why A0EWT is on, #29).
    //? ASR0 and AREF are write-only (W, SCU User's Manual p.62 and p.72): what these reads return, to put back
    //? when no cartridge is found, is libyaul's assumption, not measured.
    const uint32_t asr0_bits = MEMORY_READ(32, SCU(ASR0));
    MEMORY_WRITE(32, SCU(ASR0), DRAM_CART_ASR0);

    /* Write to A-Bus refresh */
    const uint32_t aref_bits = MEMORY_READ(32, SCU(AREF));
    MEMORY_WRITE(32, SCU(AREF), DRAM_CART_AREF);

    /* Determine ID and base address */
    if (!(_detect())) {
        /* Restore values in case we can't detect DRAM
         * cartridge */
        MEMORY_WRITE(32, SCU(ASR0), asr0_bits);
        MEMORY_WRITE(32, SCU(AREF), aref_bits);
    }
}

void *
dram_cart_area_get(void)
{
    return _base;
}

dram_cart_id_t
dram_cart_id_get(void)
{
    return _id;
}

size_t
dram_cart_size_get(void)
{
    switch (_id) {
    case DRAM_CART_ID_1MIB:
        return 0x00100000;
    case DRAM_CART_ID_4MIB:
        return 0x00400000;
    default:
        return 0;
    }
}

static bool
_detect(void)
{
    /* Check the ID */
    _id = MEMORY_READ(8, CS1(ID));
    _id &= 0xFF;

    if ((_id != DRAM_CART_ID_1MIB) && (_id != DRAM_CART_ID_4MIB)) {
        _id = DRAM_CART_ID_INVALID;
        _base = NULL;

        return false;
    }

    for (uint32_t b = 0; b < DRAM_CART_BANKS; b++) {
        MEMORY_WRITE(32, DRAM(0, b, 0x00000000), 0x00000000);
        MEMORY_WRITE(32, DRAM(1, b, 0x00000000), 0x00000000);
    }

    /* Check DRAM #0 for mirrored banks */
    const uint32_t write = 0x5A5A5A5A;
    MEMORY_WRITE(32, DRAM(0, 0, 0x00000000), write);

    for (uint32_t b = 1; b < DRAM_CART_BANKS; b++) {
        const uint32_t read = MEMORY_READ(32, DRAM(0, b, 0x00000000));

        /* Is it mirrored? */
        if (read != write) {
            continue;
        }

        /* Thanks to Joe Fenton or the suggestion to return the
         * last mirrored DRAM #0 bank in order to get a
         * contiguous address space */
        if (_id != DRAM_CART_ID_1MIB) {
            _id = DRAM_CART_ID_1MIB;
        }

        _base = (void *)DRAM(0, 3, 0x00000000);

        return true;
    }

    if (_id != DRAM_CART_ID_4MIB) {
        _id = DRAM_CART_ID_4MIB;
    }

    _base = (void *)DRAM(0, 0, 0x00000000);

    return true;
}
