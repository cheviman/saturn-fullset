/**
 *    Name:         cases.h
 *    Description:  The TV modes of the VDP1 default environment test (#384): main.c sets each one, sets Janus's
 *                  default VDP1 environment, and records the registers; vdp1_env_modes.py reads this file to work
 *                  out what each mode must leave.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_ENV_MODES_CASES_H
#define VDP1_ENV_MODES_CASES_H

// vdp1_env_modes.py reads this file: the #defines below as they are written, and one CASE line each,
// X(name, horizontal, vertical, interlace, clock), the numbers vdp2/tvmd.h's enums have (horizontal: 0 320, 1 352,
// 2 640, 3 704 dots, 4 to 7 the same on the exclusive monitor's 480 lines; vertical: 0 224, 1 240 lines;
// interlace: 0 none, 2 double-density).
//
// A disc runs one clock's cases only: the 352- and 704-dot modes take the 28 MHz clock, the others 26 MHz, and
// vdp2_tvmd_display_res_set changes it through the BIOS (ST-169-R1, CKCHG352 and CKCHG320), so each disc starts in
// its clock (user_init) and never changes it. vdp1_env_modes_26 runs clock CASE_CLOCK_26's, vdp1_env_modes_28
// CASE_CLOCK_28's.
#define CASE_CLOCK_26		26
#define CASE_CLOCK_28		28

#define CASES(X) \
	X(normal_320x224,	0,	0,	0,	CASE_CLOCK_26) \
	X(normal_320x240,	0,	1,	0,	CASE_CLOCK_26) \
	X(double_320x448,	0,	0,	2,	CASE_CLOCK_26) \
	X(hires_640x224,	2,	0,	0,	CASE_CLOCK_26) \
	X(exclusive_320x480,	4,	0,	0,	CASE_CLOCK_26) \
	X(exclusive_640x480,	6,	0,	0,	CASE_CLOCK_26) \
	X(normal_352x224,	1,	0,	0,	CASE_CLOCK_28) \
	X(hires_704x224,	3,	0,	0,	CASE_CLOCK_28) \
	X(exclusive_352x480,	5,	0,	0,	CASE_CLOCK_28) \
	X(exclusive_704x480,	7,	0,	0,	CASE_CLOCK_28)

// Each case is recorded twice: the environment vdp1_env_default_set sets (RECORD_PATH_SET), and the one
// vdp1_env_default_init fills and vdp1_env_set sets (RECORD_PATH_INIT).
#define RECORD_PATH_SET		0
#define RECORD_PATH_INIT	1

// Where main.c leaves the records, in VDP2 VRAM (vdp2-vram.bin of the dump), big-endian words: RECORD_MAGIC, the
// number of records, then RECORD_WORDS words a record: horizontal, vertical, interlace, path, MODR as the CPU
// read it, and TVMR, EWLR and EWRR as Janus wrote them (vdp1_env_regs_get). VRAM-B0's first bytes: nothing else
// here takes them.
#define RECORD_VRAM_OFFSET	0x40000
#define RECORD_MAGIC		0x0384
#define RECORD_WORDS		8

// MODR shows TVMR as the chip has it (ST-013-R3, 4.9). The native emulator writes it once a frame (vdp1.cpp's
// _refreshState), so main.c reads it RECORD_WAIT_FRAMES frames after the write.
//? Whether the console's MODR shows a TVMR write at once is not known; waiting holds for both.
#define RECORD_WAIT_FRAMES	2

#endif /* VDP1_ENV_MODES_CASES_H */
