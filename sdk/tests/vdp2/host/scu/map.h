/**
 *    Name:         map.h
 *    Description:  Stands in for Janus's scu/map.h when vdp2_vram.c is built on the PC (vdp2_test, #187):
 *                  vdp2_vram_control_set writes VRSIZE and RAMCTL through a pointer to the VDP2's register
 *                  block at its SH-2 address (VDP2_IOREG_BASE, 25F80000H), which on the PC is not memory the
 *                  test owns. Here the block is vdp2_test_ioregs, a buffer of the test, so those writes land
 *                  where the test can read them. VRAM keeps its SH-2 address: only __vdp2_vram_init's clear
 *                  takes it, and the test's cpu_dmac_memset never writes there.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_SCU_MAP_H
#define VDP2_TEST_SCU_MAP_H

#include <stdint.h>

// 512 bytes, 8-byte aligned: more than vdp2_ioregs_t on any PC compiler (MSVC pads it to 296); vdp2_test.c
// checks that it holds one.
#define VDP2_TEST_IOREGS_WORDS	64

extern uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];

#define VDP2_VRAM(x)		(0x25E00000UL + (x))
#define VDP2(x)			((uintptr_t)vdp2_test_ioregs + (x))
#define VDP2_IOREG_BASE		VDP2(0x00000000)

#endif
