/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_DRAM_CART_MAP_H_
#define _JANUS_DRAM_CART_MAP_H_

/// @file
/// @brief DRAM Cart I/O register addresses and the DRAM(t, b, x) address macro.

#include <scu/map.h>

/// @addtogroup MEMORY_MAP
/// @defgroup MEMORY_MAP_DRAM_CART_IO_REGISTERS DRAM Cart I/O
/// @ingroup MEMORY_MAP
/// @{

/// @brief DRAM Cart I/O register.
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define ID      0x00FFFFFFUL

/// @brief DRAM Cart I/O register.
/// @see MEMORY_WRITE
/// @see MEMORY_READ
#define UNKNOWN 0x007EFFFEUL

/// @}

// ASR0 holds the A-bus settings of CS0 (bits 31-16) and CS1 (bits 15-0): SCU User's Manual (third version) p.13,
// Figure 1.20, and p.62, Figure 3.24. Each half has the same fields: pre-read, pre-charge after write and after
// read, the external wait bit, the burst and normal cycle waits, the burst length and the bus size.
//
// CS0's external wait bit, A0EWT, is Figure 1.20's item 4 ("CS0 space, external wait significant bit"), after
// items 1 to 3 at bits 31 to 29: bit 28. CS1's, A1EWT, is item 19, bit 12 ("19 [bit 12] in Figure 3.24", p.64).
// At 1 the SCU holds an access while the cartridge keeps the A-bus WAIT low (p.64, the wait persists while the
// external signal is Low); at 0 it takes the data after the set waits, whatever the cartridge says.
/// @brief ASR0's external wait bit for CS0 (A0EWT).
#define DRAM_CART_ASR0_A0EWT	(1UL << 28)

// libyaul's value for a RAM cartridge, which it wrote with "Don't ask about this magic constant": CS0 with pre-charge
// after read and 3 waits for burst and normal cycles, CS1 with its external wait and 15 waits.
//? No manual page found gives the RAM cartridge's DRAM timing: the waits are libyaul's, kept as they were.
/// @brief libyaul's ASR0 for a RAM cartridge, CS0's external wait off.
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
/// @brief The ASR0 a RAM cartridge and a SAROO are read with: dram_cart_init() and saroo_ram_init() write it.
#define DRAM_CART_ASR0		(DRAM_CART_ASR0_LIBYAUL | DRAM_CART_ASR0_A0EWT)

// AREF: the A-bus refresh output on (bit 4) with 3 in its wait number (bits 3-0): SCU User's Manual p.13,
// Figure 1.21, and p.72, Figure 3.30.
//? libyaul's value, kept: no manual page gives the RAM cartridge's refresh.
/// @brief The AREF a RAM cartridge and a SAROO are read with.
#define DRAM_CART_AREF		0x00000013UL

/// @addtogroup MEMORY_MAP_AREAS
/// @{

/// @brief Specify triple for DRAM address space.
///
/// @param t The two DRAM banks when 32-Mbit.
/// @param b The four DRAM banks within two larger DRAM banks, 8-MBit each.
/// @param x The byte offset.
#define DRAM(t, b, x)                                                          \
    (CS0(x) | ((((t) & 0x01) + 2) << 21) | (((b) & 0x03) << 19))

/// @}

#endif /* _JANUS_DRAM_CART_MAP_H_ */
