/**
 *    Name:         main.c
 *    Description:  The Action Replay flash ID test disc (cheviman/saturn-chevoz#295): reads the cartridge flash's
 *                  vendor and device words through libjanus's flash_vendor_get and flash_device_get, the control
 *                  (the vendor's word read twice in one identification mode), the cartridge's ID register and the
 *                  Comms Link's STATUS byte, and leaves them in VDP2 VRAM for sdk/tests/flash_ids.py to read from
 *                  the emulator's dump.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <flash.h>
#include <arp/map.h>

#include "flash_ids_test.h"

// The cartridge's ID register: the last byte of the A-bus CS1 area, as sdk/tests/cartcode/main.c reads it.
//? That the ID sits at CS1's last byte is Yabause's and Mednafen's (chevoz's src/cart/cart.h, CART_ADDR_ID), not a
//? manual Sebas allows.
#define CART_ID_REGISTER_OFFSET	0x00FFFFFF

#define RECORD			((volatile uint16_t *)(VDP2_VRAM_ADDR(0, 0) + FLASH_IDS_TEST_RECORD_OFFSET))

// The control: the vendor's word read twice in one identification mode, with flash.h's own entry, exit and
// pauses. A chip that answers its codes gives the vendor's word both times; the getters' two words differ only
// because flash_device_get reads DEVICE_ID (#892).
static void
_control_reads(uint16_t *first, uint16_t *second)
{
	flash_command_write(FLASH_CMD_ID_ENTRY);
	__flash_id_pause();
	*first = MEMORY_READ(16, FLASH(VENDOR_ID));
	*second = MEMORY_READ(16, FLASH(VENDOR_ID));
	flash_command_write(FLASH_CMD_ID_EXIT);
	__flash_id_pause();
}

void
main(void)
{
	uint16_t first;
	uint16_t second;

	// The FRT the getters time their 10 ms pauses on (flash.h's __flash_id_pause), at phi/128: the divisor the host
	// test's model (sdk/tests/flash) runs too, and the longest wait in ticks is far under FRC's 65,536.
	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);

	const uint16_t vendor = flash_vendor_get();
	const uint16_t device = flash_device_get();
	_control_reads(&first, &second);
	const uint8_t id = MEMORY_READ(8, CS1(CART_ID_REGISTER_OFFSET));
	const uint8_t status = MEMORY_READ(8, ARP(STATUS));

	RECORD[0] = vendor;
	RECORD[1] = device;
	RECORD[2] = first;
	RECORD[3] = second;
	RECORD[4] = (uint16_t)(id << 8);
	RECORD[5] = (uint16_t)(status << 8);
	RECORD[6] = (uint16_t)(FLASH_IDS_TEST_DONE >> 16);
	RECORD[7] = (uint16_t)(FLASH_IDS_TEST_DONE & 0xFFFF);

	while (true) {
	}
}
