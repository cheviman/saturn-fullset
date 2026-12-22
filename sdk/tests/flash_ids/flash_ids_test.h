/**
 *    Name:         flash_ids_test.h
 *    Description:  Where the Action Replay flash ID test disc leaves what it read: the one source for main.c and
 *                  sdk/tests/flash_ids.py, which reads it from here (cheviman/saturn-chevoz#295).
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FLASH_IDS_TEST_H
#define FLASH_IDS_TEST_H

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 64 bytes of bank B1
// (VDP2_VRAM_ADDR(3, 0x1FFC0)), as the cartridge code disc's (sdk/tests/cartcode/cartcode_test.h). The offset is
// from the start of VDP2 VRAM, as the dump is.
#define FLASH_IDS_TEST_RECORD_OFFSET	0x7FFC0

// The record's 16-bit words, in order (big-endian, as the SH-2 writes them):
//	0	flash_vendor_get()
//	1	flash_device_get()
//	2, 3	the control: two reads of FLASH(VENDOR_ID) in one identification mode, as libyaul's getters read the
//		vendor's word for the device's (#892): both must be the vendor's
//	4	high byte: the byte the cartridge's ID register gives on the A-bus; low byte: 0
//	5	high byte: the Comms Link's STATUS byte (ARP(STATUS)); low byte: 0
//	6, 7	FLASH_IDS_TEST_DONE, written last: a record without it is a program that never got there
#define FLASH_IDS_TEST_DONE		0x464C5348UL	/* "FLSH" */

#endif /* FLASH_IDS_TEST_H */
