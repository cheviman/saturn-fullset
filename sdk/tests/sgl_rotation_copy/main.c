/**
 *    Name:         main.c
 *    Description:  When libsgl copies the rotation parameter tables to VDP2 VRAM (#1041): the steps of
 *                  spec/sgl/records/rotation_copy.txt, line by line. sdk/tests/sgl_rotation_copy.py writes the lines'
 *                  BGON and RAMCTL (rotation_copy_lines.h), builds, runs and compares.
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The record's steps: slRparaInitSet, then for each line SGL's copies of BGON and RAMCTL written, two slSynch, both
 *    tables filled in VRAM, two slSynch more, and how many of each table's 32 longwords changed. Each is printed on
 *    the SCI as the record writes it, then "done". The control, CONTROL_EACH, copies the tables at every V-blank-in,
 *    as libsgl did until #1041.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <vdp2/map.h>

#include <sgl.h>

#include "rotation_copy_lines.h"

#define TEST_TV_320X224	0x0000

/* Table A where the record has it, B 80H bytes after (ST-058-R2 6.3). */
#define TABLES		0x25E7FF00UL
#define TABLE_LONGS	32
#define TABLES_LONGS	(2 * TABLE_LONGS)
#define FILL		0x5A5A5A5AUL

#ifdef CONTROL_EACH
/* libsgl's frame (sgl_internal.h). */
extern vdp_frame_t _sgl_frame;
#endif

static void
synch_twice(void)
{
	slSynch();
	slSynch();
}

int
main(void)
{
	volatile uint32_t * const vram = (volatile uint32_t *)TABLES;

	slInitSystem(TEST_TV_320X224, NULL, 1);
#ifdef CONTROL_EACH
	_sgl_frame.rotation = VDP_FRAME_ROTATION_EACH;
#endif
	slRparaInitSet((ROTSCROLL *)TABLES);

	for (uint32_t k = 0; k < sizeof(lines) / sizeof(lines[0]); k++) {
		uint32_t changed[2] = { 0, 0 };

		vdp2_regs_word_set(BGON, lines[k].bgon);
		vdp2_regs_word_set(RAMCTL, lines[k].ramctl);
		synch_twice();
		for (uint32_t w = 0; w < TABLES_LONGS; w++) {
			vram[w] = FILL;
		}
		synch_twice();
		for (uint32_t w = 0; w < TABLES_LONGS; w++) {
			changed[w / TABLE_LONGS] += (vram[w] != FILL) ? 1 : 0;
		}
		printf("BGON %04X RAMCTL %04X: A %u B %u\n", lines[k].bgon, lines[k].ramctl, (unsigned)changed[0],
		    (unsigned)changed[1]);
	}
	printf("done\n");

	while (true) {
		slSynch();
	}
}
