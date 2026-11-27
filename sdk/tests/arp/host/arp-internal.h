/**
 *    Name:         arp-internal.h
 *    Description:  Stands in for Janus's arp-internal.h when arp.c is built on the PC (arp_test): what
 *                  arp.c uses of the real one's scu/map.h and arp/map.h is MEMORY_READ, MEMORY_WRITE
 *                  and ARP(x), so that it compiles on a 64-bit PC. Those functions are never called by
 *                  the test.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ARP_TEST_ARP_INTERNAL_H
#define ARP_TEST_ARP_INTERNAL_H

#include <stdint.h>

#define ARP(x) (0x22000000UL + (x))

#define OUTPUT  0x00080001UL
#define STATUS  0x00100001UL
#define INPUT   0x00180001UL
#define VERSION 0x00004AF0UL

// The test never reaches these; they exist so arp.c compiles.
static inline uint8_t
MEMORY_READ(int width, uint32_t addr)
{
	(void)width;
	(void)addr;
	return 0;
}

static inline void
MEMORY_WRITE(int width, uint32_t addr, uint32_t value)
{
	(void)width;
	(void)addr;
	(void)value;
}

#endif
