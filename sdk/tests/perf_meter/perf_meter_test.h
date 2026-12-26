/**
 *    Name:         perf_meter_test.h
 *    Description:  The performance meter's test (#29): the steps of its program, the marks it leaves for the
 *                  emulator and where it leaves what the meter said. The one source for times.c, screen.c and
 *                  sdk/tests/perf_meter.py, which reads it.
 *    Version:      0.1.3
 *    Created:      30-11-2026
 *    Modified:     26-12-2026 (0.1.3: the draw end's mark, #1069);
 *                  08-12-2026 (#29: the console control's ASR0)
 *    Author:       Sebastian Toyos
 */

#ifndef PERF_METER_TEST_H
#define PERF_METER_TEST_H

// THE MARKS. A mark is a write to the SCU's timer 0 compare register (T0C, 25FE0090H, ten bits) with the timers off,
// which changes nothing: --events prints it with the master's cycles. Its low seven bits are free for a number.
#define TEST_MARK_SHIFT		7
#define TEST_MARK_WAIT_IN	1	// the program's waits: the list's put and the waits for the VDPs
#define TEST_MARK_WAIT_OUT	2
#define TEST_MARK_UPDATE_IN	3	// perf_meter_update; a frame goes from one to the next
#define TEST_MARK_UPDATE_OUT	4
#define TEST_MARK_IRQ_IN	5	// Janus's VBLANK-IN and VBLANK-OUT handlers, which the meter's call
#define TEST_MARK_IRQ_OUT	6
#define TEST_MARK_COST		7	// a call's cost: the number is which, with TEST_COST_END added at its end
#define TEST_COST_END		64
// The sprite draw end, in the program's handler, which the meter's calls once it has read the count (#1069): from the
// interrupt to it is the most the meter's edge can be late. The kinds above take the three bits, so this one is kind 0
// with a number, which a 0 written to T0C isn't.
#define TEST_MARK_DRAW_END	0
#define TEST_DRAW_END_NUMBER	1

// The slave can't leave one: --events prints the master's cycles for a slave's access. It sends a character on its
// own SCI before its load and another after it, and --sci-out prints each with the slave's cycles.
#define TEST_SCI_BEGIN		0x62	// 'b'
#define TEST_SCI_END		0x65	// 'e'
// The cost of perf_meter_slave_begin and _end, in the slave's cycles: three characters, the first two with a loop
// between them, and the last two with the same loop and the two calls.
#define TEST_SCI_COST		0x63	// 'c'

// THE STEPS. Each is a load repeated for its frames: the frt_perf test's NOPS loop (8 cycles an iteration) on the
// master before the list is started and after it, and on the slave at the same time, and a list for the VDP1:
//	NOTHING	none is put
//	END	the draw end command alone
//	FEW	TEST_FEW polygons
//	MANY	TEST_MANY of them
//	CUT	one whose end is never fetched: an invalid command (code CH), and then a polygon that links to itself.
//		The native stops at the invalid command, with no draw end (emu/src/vdp1/vdp1.cpp).
//		//? What the console does with it isn't known (#608). If it goes on, the loop has no end either.
// and the slave's work:
//	NONE	nothing, and nothing has told the meter about the slave yet
//	MARKED	the loop between perf_meter_slave_begin and _end
//	IDLE	nothing, after some of either kind
//	JOB	the loop in a job for the slave (cpu/job.h)
// The interval is vdp1_sync_interval_set's. STEP(name, interval, list, before, after, slave, iterations, shown,
// frames). The first TEST_SKIP frames of a step aren't compared: they still hold the step before. The one shown is
// long enough for a second text, so that the one on the screen at the end has figures of compared frames.
#define TEST_SKIP		2
#define TEST_STEPS(STEP)						\
	STEP(light, -1, FEW, 10000, 0, NONE, 0, 0, 6)			\
	STEP(light_marked, -1, FEW, 10000, 0, MARKED, 5000, 0, 6)	\
	STEP(heavier, -1, FEW, 20000, 0, MARKED, 10000, 0, 6)		\
	STEP(late_list, -1, FEW, 40000, 0, IDLE, 0, 0, 6)		\
	STEP(job, -1, FEW, 10000, 10000, JOB, 5000, 0, 6)		\
	STEP(longer_job, -1, FEW, 0, 20000, JOB, 15000, 0, 6)		\
	STEP(long_frame, -1, FEW, 2000, 80000, IDLE, 0, 0, 6)		\
	STEP(many, -1, MANY, 10000, 0, IDLE, 0, 0, 6)			\
	STEP(nothing, -1, NOTHING, 10000, 0, IDLE, 0, 0, 6)		\
	STEP(end_only, -1, END, 10000, 0, IDLE, 0, 0, 6)		\
	STEP(cut, 1, CUT, 10000, 0, IDLE, 0, 0, 6)			\
	STEP(automatic, 0, FEW, 10000, 0, IDLE, 0, 0, 6)		\
	STEP(shown, -1, FEW, 10000, 0, JOB, 5000, 1, 40)

#define TEST_FEW		8
#define TEST_MANY		400
// The preamble's three tables, the polygons and the end.
#define TEST_TABLES_MAX		(3 + TEST_MANY + 1)
#define TEST_FRAMES_MAX		128

// The fields before perf_meter_init, with the handlers' marks already set.
#define TEST_FIELDS_BEFORE	6

// What the program takes of each zone, so that what is used isn't a round number. The heaps get a hole.
#define TEST_HEAP_A		5000
#define TEST_HEAP_HOLE		3000
#define TEST_HEAP_B		7000
#define TEST_LWRAM		12345
// vdp1_vram_partitions_set's, which leave a fifth region.
#define TEST_VDP1_CMDTS		1024
#define TEST_VDP1_TEXTURES	0x60000
#define TEST_VDP1_GOURAUDS	512
#define TEST_VDP1_CLUTS		128
// The characters are placed in blocks of 32 bytes (SPRITE_VRAM_CHAR_BLOCK_DEFAULT), 157 of them for these.
#define TEST_VDP1_CHARS		5000
#define TEST_VDP1_LUTS		2
#define TEST_VDP1_TABLES	3
// #388. VDP2 VRAM: dbgio's 16 KB of VRAM-B1 (dbgio.h's DBGIO_VDP2_DEFAULT_SIZE), NBG0's bit map of 512 x 256 dots at
// 16 colours (4 bits a dot, ST-058-R2 Table 4.10, p. 95) in VRAM-A0, where the record's bank B0 isn't, and the
// program's own ranges: the record, the back screen's colour (in dbgio's 16 KB, so counted once) and
// TEST_VDP2_OWN bytes nothing is written to.
#define TEST_DBGIO_VRAM		0x4000
#define TEST_BITMAP_WIDTH	512
#define TEST_BITMAP_HEIGHT	256
#define TEST_BITMAP_BYTES	(TEST_BITMAP_WIDTH * TEST_BITMAP_HEIGHT * 4 / 8)
#define TEST_BITMAP_BANK	0
#define TEST_BACK_OFFSET	0x7FFFE
#define TEST_BACK_BYTES		2
#define TEST_VDP2_OWN_OFFSET	0x30000
#define TEST_VDP2_OWN		4660
// Colour RAM, in mode 1 (Janus's): dbgio's 16 colours, the bit map's palette of 16 from entry 0 (two bytes an entry,
// Figure 3.10, p. 44) and the program's own TEST_CRAM_OWN bytes.
#define TEST_DBGIO_CRAM		32
#define TEST_PALETTE_BYTES	32
#define TEST_CRAM_OWN_OFFSET	0x400
#define TEST_CRAM_OWN		166
// The RAM cartridge's heap, when there is one.
#define TEST_CART		54321
// The console's control for #29: what 904837ad's dram_cart_init wrote to the SCU's ASR0, CS0's external wait off
// (A0EWT, bit 28: SCU User's Manual p.13, Figure 1.20, item 4). perf_meter_times_console_wait_off writes it right
// after dram_cart_init, so it differs from perf_meter_times_console in that write alone.
#define TEST_CART_ASR0_WAIT_OFF	0x23301FF0UL

// The reads of FRC that look for one that goes back, masked and one after another. FRC is read a byte at a time, the
// upper one first, and its TEMP register keeps the lower one meanwhile (SH7604 hardware manual 11.3, p. 304). With
// no TEMP (as the native once was, #313) a carry between the two reads gives a value 256 ticks low. There can't be
// one (#853). The reads take less than one turn of FRC.
#define TEST_TORN_READS		20000

// #1069's control: what the program adds to each of the VDP1's times, 4,000 cycles in ticks of 8.
#define TEST_VDP1_OFF_TICKS	500

// THE COSTS, each the number of its TEST_MARK_COST. EMPTY is the two marks alone, to take off the others, and LOOP
// is the control: the NOPS loop, whose cycles are known. They run with the interrupts masked.
#define TEST_COST_EMPTY		0
#define TEST_COST_LOOP		1
#define TEST_COST_COUNT_GET	2
#define TEST_COST_WAIT_PAIR	3
#define TEST_COST_FRAME_GET	4
#define TEST_COST_US_GET	5
#define TEST_COST_HWRAM		6
#define TEST_COST_LWRAM		7
#define TEST_COST_VDP1_VRAM	8
#define TEST_COST_SYNC_WAIT	9	// vdp2_sync_wait with nothing to wait for, through the meter
#define TEST_COST_SYNC_WAIT_REAL	10	// the same without it
#define TEST_COST_SHOWN_PAIR	11	// perf_meter_shown_set(false) and then (true)
#define TEST_COST_INIT		12	// perf_meter_init, once, with the interrupts on
#define TEST_COST_REPEATS	3
#define TEST_COST_LOOP_ITERATIONS	1000

// THE RECORD, in VDP2 VRAM's bank B0, which no screen reads, as --dump writes it: 32-bit words from
// TEST_RECORD_OFFSET. The done marker is written last.
//	TEST_W_DONE, TEST_W_FRAMES, and TEST_W_TORN, the reads of FRC that went back
//	TEST_W_ZONES + TEST_ZONE_WORDS * zone	size, used, free, and present * 2 + known
//	TEST_W_TIMES + TEST_FRAME_WORDS * frame	the seven times of perf_meter_frame_t, each its ticks and
//						mark * 256 + clock_div, and then the fields
#define TEST_RECORD_OFFSET	0x50000
#define TEST_DONE		0x2929D07EUL
#define TEST_W_DONE		0
#define TEST_W_FRAMES		1
#define TEST_W_TORN		2
#define TEST_W_ZONES		3
#define TEST_ZONE_WORDS		4
#define TEST_ZONES		7
#define TEST_W_TIMES		(TEST_W_ZONES + TEST_ZONE_WORDS * TEST_ZONES)
#define TEST_TIMES		7
#define TEST_FRAME_WORDS	(2 * TEST_TIMES + 1)
#define TEST_RECORD_WORDS	(TEST_W_TIMES + TEST_FRAME_WORDS * TEST_FRAMES_MAX)

// walks.c's record, in the same place and with TEST_W_DONE: for each heap (mm/mm_stats.h's mm_stats_type_t), how many
// times one page of the meter walked it, and how many blocks its walker was called for.
#define TEST_W_WALKS		1
#define TEST_WALK_WORDS		2

// The meter's first row on the screen, in times.c and in screen.c.
#define TEST_SCREEN_ROW		2

#endif /* !PERF_METER_TEST_H */
