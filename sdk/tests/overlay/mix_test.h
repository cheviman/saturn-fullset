/**
 *    Name:         mix_test.h
 *    Description:  What sdk/tests/overlay's program with overlays of C or C++ and assembly (#1167) and its three overlays
 *                  share: the values each assembly function reads and the overlays' entries.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIX_TEST_H
#define MIX_TEST_H

// Each overlay's table, in its assembly file's .rodata, and the first value of its C or C++ file's count (.data). The
// assembly function counts its calls in its own .bss, so a result tells that each of the three is the file's.
#define MIX_TEST_A_TABLE		0xA1000001, 0xA2000002, 0xA3000003, 0xA4000004
#define MIX_TEST_A_COUNT		0x0100
#define MIX_TEST_B_TABLE		0xB1000001, 0xB2000002, 0xB3000003, 0xB4000004
#define MIX_TEST_B_COUNT		0x0200
#define MIX_TEST_L_TABLE		0xC1000001, 0xC2000002, 0xC3000003, 0xC4000004
#define MIX_TEST_L_COUNT		0x0300

#ifndef __ASSEMBLER__
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The resident code's, which every overlay calls.
extern uint32_t overlay_test_mix(uint32_t a, uint32_t b);

// The entries: each adds 1 to its count and gives overlay_test_mix(what its assembly gives for x, count).
extern uint32_t mixa_run(uint32_t x);
extern uint32_t mixb_run(uint32_t x);
extern uint32_t mixl_run(uint32_t x);
// MIXL's also turns a 16x16 sprite with its own copy of liblayer2d: whether the corners are apart.
extern uint32_t mixl_turn(void);

#ifdef __cplusplus
}
#endif
#endif /* !__ASSEMBLER__ */

#endif /* MIX_TEST_H */
