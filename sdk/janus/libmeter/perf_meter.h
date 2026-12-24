/**
 *    Name:         perf_meter.h
 *    Description:  The on-screen performance meter (#29): where each frame's time goes on both SH-2, what the VDP1
 *                  takes to draw, and the memory used and free in each zone, shown and hidden with a button.
 *    Version:      0.2.1
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.2.1: what a memory query costs since #605);
 *                  24-12-2026 (0.2.0: vdp1_sync_draw_wait counts as wait, #890);
 *                  18-12-2026 (0.1.4: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  13-12-2026 (0.1.3: a doc comment for every public name, #44);
 *                  03-12-2026 (#29: a frame of more than 999 fields shows ">999")
 *    Author:       Sebastian Toyos
 *
 *    A program links it with LIBRARIES meter, starts it with one call and updates it once a frame:
 *
 *        static const perf_meter_config_t config = { .buttons = INPUT_L | INPUT_R | INPUT_Z };
 *        perf_meter_init(&config);               // before its planes, with dbgio's text (below)
 *        for (;;) {
 *            input_update();
 *            ...                                 // the frame
 *            vdp1_sync_wait();
 *            vdp2_sync_wait();
 *            perf_meter_update();
 *        }
 *
 *    What the master's time is split into. The master is always in one of these four, and each tick of its FRT
 *    (cpu/perf.h) goes to the one it is in, so the four add up to the frame, from one perf_meter_update to the next:
 *    - wait: inside vdp1_sync_wait, vdp2_sync_wait, vdp1_sync_put_wait, vdp1_sync_draw_wait (libmic3d's render_end
 *      in double-density interlace, #890), the vdp1_sync_*_put calls (which wait for the list before, when it isn't
 *      done), vdp1_sync_render's wait for the list to reach VDP1 VRAM, and
 *      vdp1_sync_interval_set. The library has its own copy of Janus's vdp_sync.c with these timed
 *      (janus_vdp_sync.c), so liblayer2d's, libgame2d's and libmic3d's calls count too. A program that waits in
 *      another way says so with perf_meter_wait_begin and _end. Any other wait is work, cpu_jobs_wait's among them,
 *      as the master runs jobs in it.
 *    - sync: Janus's VBLANK-IN and VBLANK-OUT handlers: the copies at VBLANK-IN, the program's own callbacks, and
 *      the wait for line 0 that follows a change of frame buffers. That wait is short where VCNT reads 0 on the
 *      display's first line. On an emulator where VCNT counts from VBLANK-IN (#357) it takes the whole display, and
 *      it is here and not in the work.
 *    - meter: this library's own time: perf_meter_update, the copy of the text to VRAM and the sprite draw end
 *      interrupt. What the library adds to each call it times and each handler isn't here (the costs, below).
 *    - work: all the rest. The BIOS's entry and exit of an interrupt, the program's other interrupt handlers, and
 *      a DMA that takes the bus are in whatever they interrupted or slowed down, usually the work.
 *    None of them is known ('?') if the FRT's divisor changed in the frame, if its overflow interrupt was off (a
 *    cpu_frt_init of the program's turns it off), or if the program set VBLANK-IN's or VBLANK-OUT's handler itself
 *    and not its callback (vdp_sync_vblank_in_set).
 *
 *    The slave's time is what ran on it between two updates, on its own FRT:
 *    - with the job system (cpu/job.h), the jobs that ended. The library turns its time counters on
 *      (cpu_jobs_perf_set) at the first update that finds it started, and again after a cpu_jobs_init, which turns
 *      them off: the jobs of the frame before that update ran untimed and aren't known ('?'). The call starts the
 *      FRT's counting only where it isn't on, so a program's cpu_perf counter across it keeps its time (#390);
 *    - without it, or beside it, what the program puts between perf_meter_slave_begin and _end, in what the slave
 *      runs. In a frame with those calls they are the figure, and the jobs aren't added. What is still running at
 *      the update goes in the frame it ends in, and this one's is at least the one shown ('>').
 *    With neither, it isn't known ('?', never 0).
 *
 *    The VDP1's time goes from the start of the drawing to its end:
 *    - with vdp1_sync_interval_set(1 and up) or a negative interval, the drawing starts when vdp1_sync_render writes
 *      01B to PTMR ("drawing begins when the register is written", ST-013-R3 4.3, p. 44). With 0, Janus's default,
 *      PTMR is 10B and it starts at each change of frame buffers, every field. The library takes VBLANK-OUT's
 *      interrupt as that change, when MODR's PTM1 says that PTMR is 10B.
 *      //? The manual doesn't give the change's dot. FBCR can't be written from the first H-blank IN after V-blank
 *      //? OUT to the next one (4.2, p. 38), so it seems to be there, and the start would be up to two lines early.
 *    - it ends at the sprite draw end interrupt, which the VDP1 raises when it fetches the draw end command (the SCU
 *      manual's Table 2.1, vector 4DH). EDSR's CEF becomes 1 then too, but it only says that it happened: to know
 *      when, the program would have to read it all the time, over the bus the VDP1 and the DMAs use. The library
 *      reads it once a field, when VBLANK-IN comes: the interrupt's level is 2 and VBLANK-IN's is 15, so an end in
 *      the same instant would count VBLANK-IN's handler as drawing.
 *    - an end that came inside Janus's handlers is seen when they return: the time is at most the one shown ('<').
 *      The program's own masked code delays it too, and nothing marks that.
 *    - a drawing cut by the change of frame buffers has no end (BEF stays 0, 4.6, p. 53). Its time is at least
 *      what it had at the last VBLANK-IN, where it wasn't over ('>'). So is one still drawing at the update.
 *    - a drawing that takes several fields is one time. With no drawing since the last update there is none ('-').
 *    With several ends between two updates, it is the last one. The library takes the sprite draw end's handler and
 *    calls the one the program had set before perf_meter_init. If the program sets its own later, the VDP1's time
 *    isn't known ('?').
 *
 *    The memory, in bytes. `used` is the zone's size less what is free, so it counts what isn't from an allocator:
 *    - high work RAM: malloc's heap (with Janus's TLSF). `used` has the program, Janus's own pool and the stacks;
 *    - low work RAM: its heap (mm/lwram.h), once the program has used it;
 *    - VDP1 VRAM: what sprite_vram (liblayer2d) has free, and the region outside vdp1_vram_partitions_set's four.
 *      The command tables' region is used;
 *    - sound RAM: what the sound driver has free (scsp_sound_free_get), once it is loaded (scsp_sound_loaded, #388);
 *    - VDP2 VRAM and colour RAM: what vdp2/usage.h was told (#388): dbgio's, the palettes' colour RAM, and the ranges
 *      the program and its layers added (plane_layer_usage_add, rotation_layer_usage_add). What nobody told is free.
 *      Colour RAM's size is its mode's: 800H bytes in mode 0;
 *    - the RAM cartridge: its heap (mm/dram_cart_heap.h, #388), once the program has used it. The cartridge is only
 *      there after dram_cart_init found one.
 *
 *    The text. By default it is dbgio's on the VDP2 (dbgio/dbgio.h): NBG3 at priority 7, its reads in VRAM-B1, and
 *    B1's last dbgio_vdp2_default_size() bytes, which the program leaves free. perf_meter_init takes them, with the
 *    text hidden, so that the planes set later are planned beside them (#345); dbgio's own asserts say what can't
 *    be done. dbgio must not be the program's then. Showing it turns NBG3 on and puts dbgio's 16 colours in colour
 *    RAM's bytes FE0H to FFFH (#355). Hiding it turns NBG3 off and gives the program its 16 colours back, except
 *    those it wrote meanwhile. Both happen in one VBLANK-IN, with a vdp2_sync the library calls, so the registers
 *    the program had changed by then go out with it. Nothing else of the program's is written.
 *    With PERF_METER_OUTPUT_PROGRAM the library writes nothing: the program draws perf_meter_row_get's rows its own
 *    way, while perf_meter_shown says so. That is for a program with a plane on NBG3 or its own dbgio.
 *
 *    The figures shown are one whole frame's, taken every PERF_METER_PERIOD updates. Their text is made a row an
 *    update, so no frame pays for all of it.
 *
 *    The costs beside each call are in cycles of the CPU that makes it, on the native emulator, as
 *    sdk/tests/perf_meter.py measures them in its own program. They are near and not exact: they change with where
 *    the linker puts the code. `self` counts perf_meter_update, the copy and the draw end's handler. Besides them, the
 *    meter takes, even hidden:
 *    - 260 in each call it times (the waits, the puts and vdp1_sync_render);
 *    - 150 before each of Janus's two handlers. What it takes after them isn't measured. It is as much again by its
 *      code.
 *    //? On the console nothing is measured.
 *
 *    Every call is the master's, outside interrupt handlers, but for perf_meter_slave_begin and _end.
 */

/**
 * @file
 * @brief The on-screen performance meter (#29): where each frame's time goes on both SH-2, what the VDP1 takes to draw,
 * and the memory used and free in each zone, shown and hidden with a button.
 */

#ifndef _METER_PERF_METER_H_
#define _METER_PERF_METER_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <input.h>

__BEGIN_DECLS

/// How a time is known, with the character its row shows.
typedef enum perf_meter_mark {
	PERF_METER_UNKNOWN,	///< '?': not measured
	PERF_METER_NONE,	///< '-': there was nothing to measure
	/** The time is measured exactly. */
	PERF_METER_EXACT,
	PERF_METER_AT_MOST,	///< '<'
	PERF_METER_AT_LEAST	///< '>'
} perf_meter_mark_t;

/// A time, in ticks of the FRT that counted it. Read ticks only when mark says there is one.
typedef struct perf_meter_time {
	/** The count in ticks of the FRT that measured the time. */
	uint32_t ticks;
	/// TCR's CKS1-0 of that FRT: a tick is 8 cycles at 0, 32 at 1 and 128 at 2 (SH7604 hardware manual, p. 302).
	uint8_t clock_div;
	/**
	 * How the time is known, as a perf_meter_mark_t value: PERF_METER_EXACT, PERF_METER_UNKNOWN, PERF_METER_NONE,
	 * PERF_METER_AT_MOST or PERF_METER_AT_LEAST.
	 */
	uint8_t mark;
} perf_meter_time_t;

/// A frame's times, from one perf_meter_update to the next. total is work + sync + wait + meter.
typedef struct perf_meter_frame {
	/** The whole frame: work + sync + wait + meter. */
	perf_meter_time_t total;
	/** Time the master spent in work: everything outside the three timed phases below. */
	perf_meter_time_t work;
	/**
	 * Time the master spent in VBLANK-IN and VBLANK-OUT handlers, and the wait for line 0 after a frame-buffer
	 * change.
	 */
	perf_meter_time_t sync;
	/**
	 * Time the master spent waiting inside the sync and put calls, and time the program marked with
	 * perf_meter_wait_begin and perf_meter_wait_end.
	 */
	perf_meter_time_t wait;
	/** Time the library itself spent in perf_meter_update, the text copy and the draw end handler. */
	perf_meter_time_t meter;
	/** Time the slave SH-2 spent running, on its own FRT. */
	perf_meter_time_t slave;
	/** Time VDP1 spent drawing, from the start of drawing to the sprite draw end interrupt. */
	perf_meter_time_t vdp1;
	/// The VBLANK-INs in it.
	uint32_t fields;
} perf_meter_frame_t;

/** A memory zone the meter reports on. */
typedef enum perf_meter_zone {
	/** High work RAM: malloc's heap, with Janus's TLSF. */
	PERF_METER_ZONE_HWRAM,
	/** Low work RAM: its heap (mm/lwram.h). */
	PERF_METER_ZONE_LWRAM,
	/** VDP1 VRAM: what sprite_vram has free and the region outside vdp1_vram_partitions_set's four. */
	PERF_METER_ZONE_VDP1_VRAM,
	/** VDP2 VRAM: what vdp2/usage.h was told is used; the rest is free. */
	PERF_METER_ZONE_VDP2_VRAM,
	/**
	 * Colour RAM: what vdp2/usage.h was told is used; the rest is free. Size is the mode's: 800H bytes in mode 0.
	 */
	PERF_METER_ZONE_CRAM,
	/** Sound RAM: what the sound driver has free (scsp_sound_free_get), once it is loaded. */
	PERF_METER_ZONE_SOUND_RAM,
	/**
	 * RAM cartridge: its heap (mm/dram_cart_heap.h), once the program has used it; present is false when no
	 * cartridge was found.
	 */
	PERF_METER_ZONE_CART,
	/** The number of zones. */
	PERF_METER_ZONE_COUNT
} perf_meter_zone_t;

/// A zone's memory, in bytes. present is false only for a cartridge that isn't there; used and free are 0 when known
/// is false.
typedef struct perf_meter_memory {
	/** The zone's total size in bytes. */
	uint32_t size;
	/** Bytes in use; 0 when known is false. */
	uint32_t used;
	/** Bytes free; 0 when known is false. */
	uint32_t free;
	/** False only for a cartridge that isn't there. */
	bool present;
	/** Whether the figures are measured; false when they aren't available. */
	bool known;
} perf_meter_memory_t;

/// Where the text goes.
typedef enum perf_meter_output {
	/** The library draws the text with dbgio on VDP2, NBG3 at priority 7. */
	PERF_METER_OUTPUT_DBGIO,
	/** The library writes nothing; the program draws perf_meter_row_get's rows its own way. */
	PERF_METER_OUTPUT_PROGRAM
} perf_meter_output_t;

/**
 * Configuration for perf_meter_init: the buttons that show and hide the meter, whether it starts shown, where the text
 * goes, and the text's first row with dbgio.
 */
typedef struct perf_meter_config {
	/// The buttons that show and hide it, held together on one device of the input layer (input.h): it changes
	/// when the last of them is pressed. 0 for none. The program calls input_update once a frame, and the library
	/// never does.
	input_buttons_t buttons;
	/// Whether it starts shown.
	bool shown;
	/** Where the text goes: dbgio on VDP2 or the program's own drawing. */
	perf_meter_output_t output;
	/// The text's first row with dbgio, from 0. Its rows are PERF_METER_ROWS, and they must fit.
	uint8_t row;
} perf_meter_config_t;

/// The text: the frame, the master in two rows, the slave, the VDP1, the memory's heading and a row a zone (empty with
/// no cartridge). Every row is PERF_METER_COLUMNS characters, so it covers what it showed before. A frame of more
/// than 999 fields shows them as ">999"; perf_meter_frame_get gives the count.
#define PERF_METER_ROW_FRAME	0
/** The row of the master's work time. */
#define PERF_METER_ROW_WORK	1
/** The row of the master's wait time. */
#define PERF_METER_ROW_WAIT	2
/** The row of the slave's time. */
#define PERF_METER_ROW_SLAVE	3
/** The row of the VDP1's drawing time. */
#define PERF_METER_ROW_VDP1	4
/** The row of the memory's heading. */
#define PERF_METER_ROW_HEADING	5
/** The first row of the memory zones, one each up to PERF_METER_ROW_ZONES + PERF_METER_ZONE_COUNT - 1. */
#define PERF_METER_ROW_ZONES	6
/**
 * The total number of text rows: from the frame row (0) through the heading and the zones, PERF_METER_ROW_ZONES +
 * PERF_METER_ZONE_COUNT.
 */
#define PERF_METER_ROWS		(PERF_METER_ROW_ZONES + PERF_METER_ZONE_COUNT)
/** The width of each text row in characters, 34; every row covers what it showed before. */
#define PERF_METER_COLUMNS	34

/// Updates between two sets of figures: a third of a second at 60 frames a second. One makes the rows, so it can't be
/// fewer than PERF_METER_ROWS + 1.
#define PERF_METER_PERIOD	20

/// Starts measuring. config is copied; NULL is all 0: hidden, with no button, on dbgio. It turns the sprite draw end
/// interrupt on, and it calls cpu_perf_init if the master's counter isn't running. Once in a program: about 490,000
/// cycles with dbgio, a little over a field, most of them its font and its page.
///
/// @param config The configuration to copy; NULL means all 0: hidden, with no button, on dbgio.
///
/// ### Example
/// @code{.c}
/// static const perf_meter_config_t config = {
/// 	.buttons = INPUT_L | INPUT_R | INPUT_Z,
/// 	.shown = false,
/// 	.output = PERF_METER_OUTPUT_DBGIO,
/// 	.row = 0
/// };
/// perf_meter_init(&config);
/// @endcode
void perf_meter_init(const perf_meter_config_t *config);

/// Ends a frame and starts the next one, and reads the button. Once a frame, after the waits. Hidden, 900 to 1,200
/// cycles. Shown, 1,200 to 16,000 and 9,100 on average: the most is the row of a heap, or a row and the copy of the
/// text at VBLANK-IN, which takes 4,700 once every PERF_METER_PERIOD.
///
/// ### Example
/// @code{.c}
/// // once a frame, after vdp1_sync_wait and vdp2_sync_wait
/// perf_meter_update();
/// @endcode
void perf_meter_update(void);

/// What the program does between the two counts as wait. 230 cycles the two.
///
/// ### Example
/// @code{.c}
/// perf_meter_wait_begin();
/// // the program's own wait
/// perf_meter_wait_end();
/// @endcode
void perf_meter_wait_begin(void);
/**
 * Ends the section the program marked as wait, so the time from perf_meter_wait_begin goes to the master's wait instead
 * of work.
 *
 * ### Example
 * @code{.c}
 * perf_meter_wait_end();
 * @endcode
 */
void perf_meter_wait_end(void);

/// What the slave does between the two is its time. Called by the slave, not nested; on the master they do nothing,
/// so a job either CPU may run can have them. They need no purge of the slave's cache, as they use the cache-through
/// partition. 940 cycles the two, measured while the master reads work RAM all the time; about 70 of them are in the
/// time they give.
///
/// ### Example
/// @code{.c}
/// // called by the slave, not nested
/// perf_meter_slave_begin();
/// // the slave's timed work
/// perf_meter_slave_end();
/// @endcode
void perf_meter_slave_begin(void);
/**
 * Ends the slave's timed section, stopping its FRT counter and recording the end. Called by the slave; does nothing on
 * the master.
 *
 * ### Example
 * @code{.c}
 * perf_meter_slave_end();
 * @endcode
 */
void perf_meter_slave_end(void);

/// Shows or hides the text, from the next VBLANK-IN. 100 cycles.
///
/// @param shown Whether to show or hide the text, from the next VBLANK-IN.
///
/// ### Example
/// @code{.c}
/// // show the text from the next VBLANK-IN
/// perf_meter_shown_set(true);
/// @endcode
void perf_meter_shown_set(bool shown);
/// Whether it is shown. It reads one variable.
///
/// @return true when the text is shown.
///
/// ### Example
/// @code{.c}
/// if (perf_meter_shown()) {
/// 	// the text is on screen
/// }
/// @endcode
bool perf_meter_shown(void);

/// The last frame's figures, shown or not. 75 cycles.
///
/// @param frame Where the last frame's figures are stored.
///
/// ### Example
/// @code{.c}
/// perf_meter_frame_t frame;
/// perf_meter_frame_get(&frame);
/// uint32_t us = perf_meter_us_get(&frame.total);
/// @endcode
void perf_meter_frame_get(perf_meter_frame_t *frame);

/// A time in microseconds, rounded, at the clock in force (cpu_perf_clock_get); 0 when there is none. 390 cycles.
///
/// @param time The time to convert.
/// @return A time in microseconds, rounded, at the clock in force; 0 when there is none.
///
/// ### Example
/// @code{.c}
/// perf_meter_frame_t frame;
/// perf_meter_frame_get(&frame);
/// uint32_t us = perf_meter_us_get(&frame.vdp1);
/// @endcode
uint32_t perf_meter_us_get(const perf_meter_time_t *time);

/// A zone's memory now. 260 cycles for VDP1 VRAM, 530 for high work RAM and 280 for low (24-12-2026, the native),
/// with the test's few blocks: each walks the blocks of its own heap (mm_stats_type_walk), so the cost grows with
/// them, and the cartridge's are read over the A-bus. perf_meter_update walks each heap once every PERF_METER_PERIOD
/// updates, and only while shown.
///
/// @param zone The zone to query.
/// @param memory Where the zone's memory figures are stored.
///
/// ### Example
/// @code{.c}
/// perf_meter_memory_t memory;
/// perf_meter_memory_get(PERF_METER_ZONE_VDP1_VRAM, &memory);
/// if (memory.known && memory.free < 64 * 1024) {
/// 	// free VDP1 VRAM is running low
/// }
/// @endcode
void perf_meter_memory_get(perf_meter_zone_t zone, perf_meter_memory_t *memory);

/// A row of the text, for PERF_METER_OUTPUT_PROGRAM: PERF_METER_COLUMNS characters and the end. It gives its address.
///
/// @param row The row index, less than PERF_METER_ROWS.
/// @return The row's text, PERF_METER_COLUMNS characters and the end.
///
/// ### Example
/// @code{.c}
/// // with .output = PERF_METER_OUTPUT_PROGRAM, each frame after perf_meter_update():
/// for (uint32_t row = 0; row < PERF_METER_ROWS; row++) {
/// 	const char *text = perf_meter_row_get(row);
/// 	// the program draws text, PERF_METER_COLUMNS characters and the end
/// }
/// @endcode
const char *perf_meter_row_get(uint32_t row);

__END_DECLS

#endif /* !_METER_PERF_METER_H_ */
