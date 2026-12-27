/**
 *    Name:         rate.c
 *    Description:  The log's rate at both CPU clocks (#1079): a line of the master's and one of the slave's at 320 dots,
 *                  a line still on the wire when the program changes to 352, both CPUs' at 352, and back
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    sci_out.py times each character in --sci-out's cycles, which are the CPU's own clock's: it knows which clock each
 *    line was sent at by its text.
 */

#include <janus.h>

static const char * volatile _slave_line __uncached;
static volatile uint32_t _slave_done __uncached;

static void
slave_entry(void)
{
	log_error("slave %s", _slave_line);
	_slave_done = 1;
}

// Both CPUs log a line, and both FIFOs are empty after it.
static void
both_log(const char *line)
{
	log_error("master %s", line);

	_slave_line = line;
	_slave_done = 0;
	// Again at each clock: the change stops the slave, and Janus starts it as it was (#238).
	cpu_dual_slave_set(slave_entry);
	cpu_dual_slave_notify();
	while (_slave_done == 0) {
	}

	// 30 characters are 31 ms.
	for (uint32_t i = 0; i < 6; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
width_set(vdp2_tvmd_horz_t width)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, width, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	width_set(VDP2_TVMD_HORZ_NORMAL_A);
	both_log("at 320 dots");

	// Most of it is still in the FIFO at the change.
	log_error("over the change to 352 ........................................");
	width_set(VDP2_TVMD_HORZ_NORMAL_B);
	both_log("at 352 dots");

	log_error("over the change to 320 ........................................");
	width_set(VDP2_TVMD_HORZ_NORMAL_A);
	both_log("at 320 again");

	log_error("end");

	while (true) {
	}
}
