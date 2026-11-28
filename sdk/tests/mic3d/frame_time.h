/**
 *    Name:         frame_time.h
 *    Description:  Where libmic3d's test program leaves the master's and the slave's time of its last frame
 *                  (#114): the one source for main.c and mic3d.py, which reads it.
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_FRAME_TIME_H
#define MIC3D_FRAME_TIME_H

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: just under the back screen's word
// at bank B1's end (main.c's BACK_VRAM) and past dbgio's page (H'7E000-H'7EFFF). Offset from the start of VDP2
// VRAM. Its 32-bit words, big-endian, written after every frame's work:
//	0	the master's FRT ticks from the frame's start to render_end (cpu_perf_ticks_get)
//	1	the same in microseconds (cpu_perf_us_get, by the clock in force)
//	2	the slave's ticks for its part of the frame, read by the master through the cache-through partition
//	3	the same in microseconds
//	4	the CPUs libmic3d draws with (render_cpus_t: 0 the master alone, 1 split, #115)
//	5	FRAME_TIME_DONE
#define FRAME_TIME_RECORD_OFFSET	0x7FFE0
#define FRAME_TIME_W_MASTER_TICKS	0
#define FRAME_TIME_W_MASTER_US		1
#define FRAME_TIME_W_SLAVE_TICKS	2
#define FRAME_TIME_W_SLAVE_US		3
#define FRAME_TIME_W_CPUS		4
#define FRAME_TIME_W_DONE		5
#define FRAME_TIME_WORDS		6
#define FRAME_TIME_DONE			0x54494D45UL	/* "TIME" */

#endif /* !MIC3D_FRAME_TIME_H */
