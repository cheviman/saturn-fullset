/**
 *    Name:         smem_test.h
 *    Description:  Where the SMEM test disc leaves what it read, and the bytes it writes with SETSMEM: the one
 *                  source for main.c and sdk/tests/smem_intback.py, which reads both from here (#151).
 *    Version:      0.1.0
 *    Created:      22-11-2026
 *    Modified:     22-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMEM_TEST_H
#define SMEM_TEST_H

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 64 bytes of bank B1
// (VDP2_VRAM_ADDR(3, 0x1FFC0)). VDP2 never writes its VRAM itself and the program draws nothing, so only this
// program writes there after Janus's start-up; Janus's back screen colour is at bank A0's end, not here
// (libjanus/kernel/reset-internal.c). The offset is from the start of VDP2 VRAM, as the dump is.
#define SMEM_TEST_RECORD_OFFSET	0x7FFC0

// The record's 16-bit words, in order (big-endian, as the SH-2 writes them):
//	0, 1	SMEM1-4 as the first INTBACK returned them in OREG12-15, before the program writes anything
//	2	high byte: OREG31 after that INTBACK (its echo, 10H); low byte: OREG31 after SETSMEM (17H)
//	3, 4	SMEM1-4 as a second INTBACK returned them, after SETSMEM
//	5	high byte: OREG31 after the second INTBACK (10H); low byte: 0
//	6, 7	SMEM_TEST_DONE, written last: a record without it is a program that never got there
#define SMEM_TEST_DONE		0x534D454DUL	/* "SMEM" */

// What the program writes with SETSMEM, SMEM1 first: bytes no other run gives, so reading them back is the
// SETSMEM of this program and nothing else.
#define SMEM_TEST_SET0		0x5A
#define SMEM_TEST_SET1		0xC3
#define SMEM_TEST_SET2		0x0F
#define SMEM_TEST_SET3		0x81

#endif /* SMEM_TEST_H */
