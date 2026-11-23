/**
 *    Name:         cartcode_test.h
 *    Description:  Where the cartridge code test disc leaves what it read: the one source for main.c and
 *                  sdk/tests/cart_intback.py, which reads it from here (#156).
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CARTCODE_TEST_H
#define CARTCODE_TEST_H

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 64 bytes of bank B1
// (VDP2_VRAM_ADDR(3, 0x1FFC0)), as the SMEM disc's (sdk/tests/smem/smem_test.h says why nothing else writes
// there). The offset is from the start of VDP2 VRAM, as the dump is.
#define CARTCODE_TEST_RECORD_OFFSET	0x7FFC0

// The record's 16-bit words, in order (big-endian, as the SH-2 writes them):
//	0	high byte: OREG8 after INTBACK (the cartridge code); low byte: OREG31 after it (its echo, 10H)
//	1	high byte: the byte the cartridge's ID register gives on the A-bus; low byte: 0
//	2, 3	CARTCODE_TEST_DONE, written last: a record without it is a program that never got there
#define CARTCODE_TEST_DONE		0x43415254UL	/* "CART" */

#endif /* CARTCODE_TEST_H */
