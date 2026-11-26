/**
 *    Name:         tvmd.h
 *    Description:  Stands in for Janus's vdp2/tvmd.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): only the Stunner's VDP2 latch, which smpc_peripheral.c switches and reads in
 *                  SH-2 direct mode (#36). The test feeds INTBACK results and never runs that VBLANK-IN path:
 *                  the input sample's gun cases check it on the emulator.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_VDP2_TVMD_H
#define SMPC_TEST_VDP2_TVMD_H

#include <stdbool.h>
#include <stdint.h>

// smpc_test.c defines them: the first does nothing, the second reports no latch.
void vdp2_tvmd_external_latch_set(bool enable);
bool vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt);

#endif
