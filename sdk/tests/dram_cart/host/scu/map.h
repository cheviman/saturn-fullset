/**
 *    Name:         map.h
 *    Description:  Stands in for Janus's scu/map.h when the RAM cartridge's detection (dram-cart.c) is built on the
 *                  PC (dram_cart_test, #29): MEMORY_READ and MEMORY_WRITE go to the A-bus and SCU registers that
 *                  dram_cart_test.c models, so Janus's own dram-cart/map.h (the cartridge's ID and DRAM banks) is
 *                  used as it is.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     26-12-2026 (0.2.0: CS2, for the SAROO's ID, #1062); 08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRAM_CART_TEST_SCU_MAP_H
#define DRAM_CART_TEST_SCU_MAP_H

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The areas and the two SCU registers dram-cart.c names, at their addresses in Janus's scu/map.h and scu/scu/map.h.
#define CS0(x)			(0x22000000UL + (x))
#define CS1(x)			(0x24000000UL + (x))
#define CS2(x)			(0x25800000UL + (x))
#define DUMMY(x)		(0x25000000UL + (x))
#define SCU(x)			(0x25FE0000UL + (x))

#define ASR0			0x00B0UL
#define AREF			0x00B8UL

// Every access goes to dram_cart_test.c by its width: an address the model doesn't know fails the test.
#define MEMORY_READ(t, x)	host_bus_read ## t((unsigned long)(x))
#define MEMORY_WRITE(t, x, y) do {						\
	host_bus_write ## t((unsigned long)(x), (uint32_t)(y));			\
} while (false)

uint8_t host_bus_read8(unsigned long address);
uint16_t host_bus_read16(unsigned long address);
uint32_t host_bus_read32(unsigned long address);
void host_bus_write8(unsigned long address, uint32_t value);
void host_bus_write16(unsigned long address, uint32_t value);
void host_bus_write32(unsigned long address, uint32_t value);

#endif
