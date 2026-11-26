/**
 *    Name:         region_test.h
 *    Description:  The disc region test (#39): the word its program leaves in VDP2 VRAM once it runs. The one
 *                  source for main.c and sdk/tests/region.py, which reads it.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef REGION_TEST_H
#define REGION_TEST_H

// The record, one 32-bit word in VDP2 VRAM at REGION_RECORD_OFFSET, as tls's: VRAM the program's planes don't use,
// which the emulator dumps (framecheck.py's vdp2-vram.bin). REGION_RAN when the program ran: a console that refuses
// the disc never starts it, and the word holds whatever the BIOS left there.
#define REGION_RECORD_OFFSET		0x7FE00
#define REGION_RAN			0x52474E21	// "RGN!"

#endif /* !REGION_TEST_H */
