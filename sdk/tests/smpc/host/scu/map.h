/**
 *    Name:         map.h
 *    Description:  Stands in for Janus's scu/map.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): MEMORY_READ and MEMORY_WRITE go to the SMPC register bank smpc_test.c
 *                  keeps, so Janus's own smpc/map.h (register addresses) is used as it is.
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_SCU_MAP_H
#define SMPC_TEST_SCU_MAP_H

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The SMPC's registers are byte wide (smpc/map.h's odd addresses), and the parser only reads and writes
// bytes: a 16 or 32-bit access names host_smpc_read16 or host_smpc_read32, which nothing defines, and
// the link says so.
#define MEMORY_READ(t, x)	host_smpc_read ## t((unsigned long)(x))
#define MEMORY_WRITE(t, x, y) do {						\
	host_smpc_write ## t((unsigned long)(x), (uint8_t)(y));		\
} while (false)

// smpc_test.c defines them over its register bank: an address outside the SMPC's fails the test.
uint8_t host_smpc_read8(unsigned long address);
void host_smpc_write8(unsigned long address, uint8_t value);

#endif
