/**
 *    Name:         overlay_test.h
 *    Description:  What the overlay test's resident code and its three overlays share (#905): each overlay's
 *                  constants, which the resident code computes the expected results from, and the resident function
 *                  every overlay calls.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef OVERLAY_TEST_H
#define OVERLAY_TEST_H

#include <stdint.h>

// Each overlay's read-only table (its .rodata), its count's first value (its .data) and its sum's (its .bss, 0): a
// result that holds all three tells which overlay ran, that its data was the file's, and that a second load started
// them again.
#define OVERLAY_TEST_ALPHA_TABLE	{ 0xA1A1A1A1UL, 0xA2A2A2A2UL, 0xA3A3A3A3UL, 0xA4A4A4A4UL }
#define OVERLAY_TEST_ALPHA_COUNT	0x0100UL
#define OVERLAY_TEST_BETA_TABLE		{ 0xB1B1B1B1UL, 0xB2B2B2B2UL, 0xB3B3B3B3UL, 0xB4B4B4B4UL }
#define OVERLAY_TEST_BETA_COUNT		0x0200UL
#define OVERLAY_TEST_GAMMA_TABLE	{ 0xC1C1C1C1UL, 0xC2C2C2C2UL, 0xC3C3C3C3UL, 0xC4C4C4C4UL }
#define OVERLAY_TEST_GAMMA_COUNT	0x0300UL

// The resident code's, which every overlay calls: an overlay's call into the program.
extern uint32_t overlay_test_mix(uint32_t a, uint32_t b);

// The overlays' entries: each adds 1 to its count and x to its sum, and gives
// overlay_test_mix(table[x & 3], (count << 16) | sum).
extern uint32_t alpha_run(uint32_t x);
extern uint32_t beta_run(uint32_t x);
extern uint32_t gamma_run(uint32_t x);

#endif /* OVERLAY_TEST_H */
