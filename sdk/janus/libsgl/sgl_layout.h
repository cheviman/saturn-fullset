/**
 *    Name:         sgl_layout.h
 *    Description:  SGL's start and memory map (#269), shared by libsgl's description of the start (start.c, #583)
 *                  and its default work area, from spec/sgl/system.md (#260)
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *                  09-12-2026 (start.c, Janus's start's description, in place of libsgl's start files, #583)
 *                  14-12-2026 (the transfer list's size, where the master's stack ends, #746)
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

/* The transfer list at TransList, the start of the system area (system.md, "The system area: the transfer list and
 * the master's stack", #746): at most 20 transfers of 12 bytes, the SCU's indirect DMA table, three longwords a
 * transfer (docs/decisions.md, #275). The rest of the area, from the list's end up to MasterStack, is the master's
 * stack: 060FB8F0 to 060FFC00 with SaturnRingLib's values. */
#define SGL_TRANS_LIST_ENTRIES		20
#define SGL_TRANS_LIST_ENTRY_SIZE	12
#define SGL_TRANS_LIST_SIZE		(SGL_TRANS_LIST_ENTRIES * SGL_TRANS_LIST_ENTRY_SIZE)

#endif /* _JANUS_SGL_LAYOUT_H_ */
