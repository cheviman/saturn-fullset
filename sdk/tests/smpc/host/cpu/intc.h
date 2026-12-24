/**
 *    Name:         intc.h
 *    Description:  Stands in for Janus's cpu/intc.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): the SR's interrupt mask the System Manager handler raises around its answer
 *                  (#443), kept in a variable, as the PC has no SH-2 status register.
 *    Version:      0.1.1
 *    Created:      03-12-2026
 *    Modified:     23-12-2026 (0.1.1: the SMPC's level, #998)
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_CPU_INTC_H
#define SMPC_TEST_CPU_INTC_H

#include <stdint.h>

// Janus's value (cpu/intc.h): VBLANK-IN's level, the highest the SCU gives (SCU User's Manual Table 2.1, p.27)
#define CPU_INTC_PRIORITY_VBLANK_IN 15
// The SMPC's own (the same table)
#define CPU_INTC_PRIORITY_SYSTEM_MANAGER 8

// smpc_test.c defines them over its own variable
uint8_t cpu_intc_mask_get(void);
void cpu_intc_mask_set(uint8_t mask);

#endif
