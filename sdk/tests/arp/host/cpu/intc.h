/**
 *    Name:         intc.h
 *    Description:  Stands in for Janus's cpu/intc.h when arp.c is built on the PC (arp_test): the test
 *                  uses a variable as the SR mask, so cpu_intc_mask_get and cpu_intc_mask_set read and
 *                  write it instead of the SH-2's sr register.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ARP_TEST_CPU_INTC_H
#define ARP_TEST_CPU_INTC_H

#include <stdint.h>

// arp_test.c defines it: the SH-2's SR is not there to read.
extern uint8_t arp_test_sr_mask;

static inline uint8_t
cpu_intc_mask_get(void)
{
	return arp_test_sr_mask;
}

static inline void
cpu_intc_mask_set(uint8_t mask)
{
	arp_test_sr_mask = mask;
}

#endif
