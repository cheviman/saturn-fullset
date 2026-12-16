/**
 *    Name:         tvmd.h
 *    Description:  Stands in for Janus's vdp2/tvmd.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): only the Stunner's VDP2 latch, which smpc_peripheral.c switches and reads in
 *                  SH-2 direct mode (#36). The test feeds INTBACK results and never runs that VBLANK-IN path:
 *                  the input sample's gun cases check it on the emulator. Also the display and VBLANK reads of
 *                  the INTBACK after the VBLANK-IN callbacks (#835), a path the test doesn't run either.
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *                  16-12-2026 (0.2.0: vdp2_tvmd_display and vdp2_tvmd_vblank_in, #835)
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_VDP2_TVMD_H
#define SMPC_TEST_VDP2_TVMD_H

#include <stdbool.h>
#include <stdint.h>

// smpc_test.c defines them: the first does nothing, the second reports no latch.
void vdp2_tvmd_external_latch_set(bool enable);
bool vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt);

// smpc_test.c defines them too: the display on and inside the V blank
bool vdp2_tvmd_display(void);
bool vdp2_tvmd_vblank_in(void);

#endif
