/**
 *    Name:         flash.h
 *    Description:  Stands in for Janus's flash.h when arp.c is built on the PC (arp_test): declares
 *                  flash_vendor_get as the real one does (static inline), so arp_detect compiles. The real
 *                  one reads the cartridge's flash; the test never calls arp_detect.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef ARP_TEST_FLASH_H
#define ARP_TEST_FLASH_H

#include <stdint.h>

static inline uint16_t
flash_vendor_get(void)
{
	// The test never calls arp_detect, so this is never reached.
	return 0xFFFF;
}

#endif
