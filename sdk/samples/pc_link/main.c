/**
 *    Name:         main.c
 *    Description:  The PC link sample (#1076): a program that only waits for a PC on the serial line. The PC reads memory,
 *                  writes it and runs programs with ssshell, or with anything that speaks libssusb's protocol
 *                  (docs/pc-link.md). The screen says the rate to open the port at, and what has come.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program that comes to run waits whole in low work RAM, so it can be as large as high work RAM has room for, and
 *    this one goes on if it comes damaged. It can't be one with sections of its own in low work RAM (LOW_WORK_RAM): those
 *    are a file of its disc.
 */

#include <janus.h>

#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

// 26.8741 MHz, the CPU's clock at 320 dots, over 512: the SCI's fourth rate. At its second, 104977, this program's V-blank
// interrupts lose characters (docs/pc-link.md).
#define RATE			52488

// What the PC may write, and the staging of what it runs: high work RAM from 0x06004000 to its end, and the run's part.
#define FREE_SIZE		(LWRAM_SIZE - STAGING_SIZE)
#define STAGING_SIZE		(0x000FC000 + PC_LINK_STAGING_RUN_SIZE)

#define ESC_CURSOR_HOME		"\x1b[H"
#define ESC_CLEAR		"\x1b[2J"

void
main(void)
{
	const pc_link_config_t config = {
		.rate = RATE,
		.staging = { (void *)LWRAM(FREE_SIZE), STAGING_SIZE }
	};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	const pc_link_result_t result = pc_link_open(&config);

	while (true) {
		pc_link_counts_t counts;

		pc_link_poll();
		pc_link_counts_get(&counts);

		dbgio_puts(ESC_CURSOR_HOME ESC_CLEAR);
		dbgio_puts("\n  PC LINK\n\n");
		if (result == PC_LINK_OK) {
			dbgio_printf("  %lu bit/s, 8 bits, no parity\n\n", pc_link_rate_get());
			dbgio_printf("  done     %lu\n", counts.done);
			dbgio_printf("  refused  %lu\n", counts.refused);
			dbgio_printf("  damaged  %lu\n", counts.damaged);
			dbgio_printf("  overruns %lu, framing errors %lu\n", counts.overruns, counts.framings);
		} else {
			dbgio_printf("  not open: %i\n", (int)result);
		}
		dbgio_flush();

		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
