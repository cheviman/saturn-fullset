/*
 *    Name:         main.c
 *    Description:  256 bytes exchanged with a PC over the Action Replay's Comms Link with arp_byte_xchg
 *                  (cheviman/saturn-chevoz#317). The PC sends PC_BYTE(i); the disc answers the first with A5H and each
 *                  later one with the byte before it XOR 5AH, so the PC sees that what it sent arrived. The disc counts
 *                  the bytes that aren't PC_BYTE(i). With nothing on the PC side the first call waits on STATUS, and
 *                  the screen stays at "waiting". sdk/tests/comms_link.py is the PC side.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"comms_link 0.1.0"
#define BYTES			256
#define PC_BYTE(i)		((uint8_t)(((i) * 7) + 3))
#define FIRST_REPLY		0xA5
#define REPLY_XOR		0x5A

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[1;1H" VERSION "\n\nwaiting for the PC");
	_show();
	(void)printf("comms: waiting\n");

	uint8_t reply = FIRST_REPLY;
	uint32_t wrong = 0;

	for (uint32_t i = 0; i < BYTES; i++) {
		const uint8_t got = arp_byte_xchg(reply);

		if (got != PC_BYTE(i)) {
			wrong++;
		}
		reply = got ^ REPLY_XOR;
	}

	dbgio_printf("\x1b[5;1Hexchanged %d, wrong %lu", BYTES, (unsigned long)wrong);
	(void)printf("comms: exchanged %d wrong %lu\n", BYTES, (unsigned long)wrong);
	(void)printf("comms: done\n");

	for (;;) {
		_show();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
