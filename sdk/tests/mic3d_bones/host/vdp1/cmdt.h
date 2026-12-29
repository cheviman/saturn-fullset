/**
 *    Name:         cmdt.h
 *    Description:  A VDP1 command table with the names of Janus's vdp1/cmdt.h, for the PC's build of mic3d/bones.h (#1162):
 *                  its words alone, in the same order
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_BONES_HOST_CMDT_H
#define MIC3D_BONES_HOST_CMDT_H

#include <stdint.h>

typedef struct vdp1_cmdt {
	uint16_t cmd_ctrl, cmd_link, cmd_pmod, cmd_colr, cmd_srca, cmd_size;
	int16_t cmd_xa, cmd_ya, cmd_xb, cmd_yb, cmd_xc, cmd_yc, cmd_xd, cmd_yd;
	uint16_t cmd_grda, reserved;
} __attribute__((aligned(32))) vdp1_cmdt_t;

#endif /* !MIC3D_BONES_HOST_CMDT_H */
