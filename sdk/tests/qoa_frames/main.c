/**
 *    Name:         main.c
 *    Description:  The QOA frames disc (#369): walks each of cases.c's files with libcodec and writes what came out to
 *                  VDP2 VRAM for sdk/tests/qoa_frames.py. An address error is caught, so the record says in which
 *                  case it was: the back screen is then red, and green when every case was walked.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "qoa_frames_test.h"
// Written by qoa_frames.py: CASES, and each case's file and its bytes.
#include "cases.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, QOAF_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1 (tests/jobs's BACK_VRAM).
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

#define WAITING_COLOR	RGB1555(1, 0, 0, 8)
#define WALKED_COLOR	RGB1555(1, 0, 16, 0)
#define CRASHED_COLOR	RGB1555(1, 31, 0, 0)

_Static_assert(CASES <= QOAF_CASES_MAX, "the record has room for every case");

// The program doesn't go back: the access that failed would fail again.
static void __interrupt_handler
_address_error(void)
{
	RECORD[QOAF_W_DONE] = QOAF_CRASHED;
	*(volatile uint16_t *)BACK_VRAM = CRASHED_COLOR.raw;
	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, WAITING_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < QOAF_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[QOAF_W_MAGIC] = QOAF_MAGIC;
	RECORD[QOAF_W_CASES] = CASES;

	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR, _address_error);

	for (uint32_t n = 0; n < CASES; n++) {
		uint32_t words[QOAF_CASE_WORDS];

		RECORD[QOAF_W_CASE_NOW] = n;
		walk(cases[n].file, cases[n].size, words);
		for (uint32_t i = 0; i < QOAF_CASE_WORDS; i++) {
			RECORD[QOAF_W_CASE0 + n * QOAF_CASE_WORDS + i] = words[i];
		}
	}

	RECORD[QOAF_W_DONE] = QOAF_DONE;
	vdp2_scrn_back_color_set(BACK_VRAM, WALKED_COLOR);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
