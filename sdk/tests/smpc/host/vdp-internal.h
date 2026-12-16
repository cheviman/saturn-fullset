/**
 *    Name:         vdp-internal.h
 *    Description:  Stands in for Janus's vdp-internal.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): the V counter's blank and the V blank's length that the INTBACK after the
 *                  VBLANK-IN callbacks (#835) reads. The PC has no VDP2, and the test never runs that VBLANK-IN
 *                  path: sdk/tests/intback_after.py checks it on the emulator.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_VDP_INTERNAL_H
#define SMPC_TEST_VDP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

// smpc_test.c defines them
bool __vdp2_tvmd_vcount_blank(void);
uint32_t __vdp2_tvmd_vblank_us(void);

#endif
