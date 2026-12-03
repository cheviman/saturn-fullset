/**
 *    Name:         refuse.c
 *    Description:  A vector scu_ic_ihr_set() and scu_ic_ihr_get() don't accept (#425): SCU_MAC_REFUSE_GET asks for the
 *                  handler of 60H, past the table, and without it 4EH, which is no interrupt (SCU User's Manual, Table
 *                  2.1, p.27), is set. Each must stop the program with the crash's "Vector refused" report, in a
 *                  libjanus built with NDEBUG too; scu_mac.py --refused reads the line before and the line after from
 *                  Mednafen's debug port and the crash's text from the SCI.
 *    Version:      0.1.1
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// 4EH: IST's bit 14 has no factor. 60H: past external interrupt 15.
#define VECTOR_NO_FACTOR	0x4E
#define VECTOR_PAST		0x60

#ifndef SCU_MAC_REFUSE_GET
static void
_handler(void)
{
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	dbgio_printf("scu_mac refuse before\n");
	dbgio_flush();

#ifdef SCU_MAC_REFUSE_GET
	(void)scu_ic_ihr_get((scu_ic_interrupt_t)VECTOR_PAST);
#else
	scu_ic_ihr_set((scu_ic_interrupt_t)VECTOR_NO_FACTOR, _handler);
#endif

	dbgio_printf("scu_mac refuse survived\n");
	dbgio_flush();

	for (;;) {
	}
}
