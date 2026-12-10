/**
 *    Name:         sgl_layout.h
 *    Description:  SGL's start and memory map (#269), shared by libsgl's description of the start (start.c, #583)
 *                  and its default work area, from spec/sgl/system.md (#260)
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *                  09-12-2026 (start.c, Janus's start's description, in place of libsgl's start files, #583)
 *    Author:       Sebastian Toyos
 *
 *    Plain #defines only: the assembler's preprocessor read this file too until #583 (start.sx, sgl-crt0.sx), and a
 *    linker script or a probe in assembly still may.
 */

#ifndef _JANUS_SGL_LAYOUT_H_
#define _JANUS_SGL_LAYOUT_H_

/* SR at main: 000000F0, the interrupt mask bits I3-I0 (bits 7-4) all set, so main starts with every interrupt
 * masked (system.md, "What SGL's start does before main"). */
#define SGL_START_SR		0x000000F0

/* The reserved system area of both measured link maps (system.md, "The memory map", SYSTEM_START and
 * SYSTEM_END): TransList at its start, the master's stack below its end. The heap runs from the BSS's end to
 * its start. */
#define SGL_SYSTEM_START	0x060FB800
#define SGL_SYSTEM_END		0x060FFC00

/* MasterStack and TransList with SaturnRingLib's defaults (system.md, "The work area with SaturnRingLib's
 * defaults"): the system area's end and start. */
#define SGL_MASTER_STACK	SGL_SYSTEM_END
#define SGL_TRANS_LIST		SGL_SYSTEM_START

#endif /* _JANUS_SGL_LAYOUT_H_ */
