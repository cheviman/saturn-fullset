/**
 *    Name:         draw_list_work.h
 *    Description:  draw_list in the program's memory (#579): a frame's VDP1 commands built in entries of a work
 *                  area the program gives, in two halves that alternate each frame, each command with only the words
 *                  the program writes in it; each window sorted by a 16-bit key; the list sent by the SCU's indirect
 *                  DMA from a table in the program's memory, every table with only the words it is given.
 *    Version:      0.4.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.4.0: records drawn before the close, in parts, by the two SH-2s at once, and a work in
 *                  parts in the call, #1043, #1044);
 *                  18-12-2026 (0.3.1: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  14-12-2026 (0.3.0: a later window's two tables open to the program between the close and the send,
 *                  for the words the VDP1 doesn't read, #509);
 *                  13-12-2026 (0.2.2: a doc comment for every public name, #44);
 *                  10-12-2026 (0.2.1: draw_list_work_send's cost, #624; 0.2.0: the sizes as the program has them, the
 *                  halves, the points, the shift's range, the words of a longword, the screen's window and a command over the screen, the records drawn at
 *                  the close, a later window refused, the refusals counted, the corner a command starts at, the
 *                  screen cleared at each frame's start, #579)
 *    Author:       Sebastian Toyos
 *
 *    What draw_list.h's list does from its own heap, writing every table whole (draw_list_begin, draw_list_submit),
 *    this one does in memory the program owns, so the program decides what each word of VDP1 VRAM holds:
 *
 *    - The entries. Each frame builds its commands in one half of the work area, the next frame in the other
 *      (draw_list_work_close moves), so a list can go to VDP1 VRAM while the next one is built and nothing waits for
 *      it. An entry is a command table and draw_list's key and link after it. A command taken now comes from the
 *      half's last entry down; one drawn at the frame's close, from the last down after them or from the first up.
 *      draw_list never clears an entry: the words the program doesn't write hold what the entry held, an earlier
 *      frame's command in the same half or what the program left there.
 *    - The words sent. The VDP1 reads 1EH bytes of a command table, whose boundary is 20H (ST-013-R3, Command
 *      Table, p. 24): a program may send the first 15 words of each table and leave the 16th as VDP1 VRAM holds it.
 *    - The tables before the commands and the end (the head, draw_list_work_close, and draw_list_work_t's end),
 *      written word by word with only the words their masks name, when the list is sent.
 *    - The far and near limits by a 16.16 z: a command is kept when z is past the near limit, the distance the
 *      program keeps shifted right, and not past its window's far limit, in whole units over the near one; its key
 *      is z less the near limit, in whole units.
 *
 *    - The records drawn before the close, if the program says one is ready (draw_list_work_record_ready): the slave
 *      SH-2 draws them while the master goes on with the frame, and the master helps at the close with the ones left.
 *      The list is the same whichever drew them.
 *
 *    A frame:
 *
 *        draw_list_work_init(&work);                  // once: the work area, its sizes, the windows' memory
 *        draw_list_work_near_set(&distance, 1);
 *        ...
 *        uint16_t *command = draw_list_work_take(z);  // a sprite: its words written by the program
 *        ...
 *        draw_list_work_close(head, 2);               // each window sorted, the SCU's table built
 *        draw_list_work_send();                       // in the V-blank-out: the head, the end, the transfer
 *
 *    Nothing here reads draw_list.h's state, and draw_list.h's calls don't read this one's: a program uses one of
 *    the two for its VDP1 list. This file builds on the PC too (of Janus's headers only vdp1/corners.h, which is
 *    plain C): the SCU and VDP1 VRAM are reached through draw_list_work_bus.c, which a test on the PC replaces with
 *    its own.
 */

/**
 * @file
 * @brief draw_list in the program's memory (#579): a frame's VDP1 commands built in entries of a work area the program
 * gives, in two halves that alternate each frame, each command with only the words the program writes in it; each
 * window sorted by a 16-bit key; the list sent by the SCU's indirect DMA from a table in the program's memory, every
 * table with only the words it is given.
 */

#ifndef _LAYER2D_DRAW_LIST_WORK_H_
#define _LAYER2D_DRAW_LIST_WORK_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// A command table: 20H bytes, 16 words (ST-013-R3, Command Table, p. 24; Table 6.1's +00H to +1CH and the word at
/// +1EH the VDP1 doesn't read).
#define DRAW_LIST_WORK_TABLE_WORDS	16
/** The size in bytes of a command table, 32 (16 words), the VDP1's boundary (ST-013-R3, Command Table, p. 24). */
#define DRAW_LIST_WORK_TABLE_BYTES	32
/// The words the VDP1 reads of a table: its first 1EH bytes (p. 24).
#define DRAW_LIST_WORK_READ_WORDS	15

/// An entry: the table, then draw_list's key and link, one word each.
#define DRAW_LIST_WORK_KEY_WORD		16
/** The word index of an entry's link, 17, after the table's 16 words and the key at word 16. */
#define DRAW_LIST_WORK_LINK_WORD	17
/** The smallest size in bytes of an entry, 36: the 32-byte table plus the key and link words. */
#define DRAW_LIST_WORK_ENTRY_MIN_BYTES	36

/// The tables a frame's list has before the program's head: table 0, which the VDP1 reads first every frame (§5.4,
/// p. 66), and which the program writes once (a system clip, §7.1).
#define DRAW_LIST_WORK_HEAD_TABLE	1

/// A window without a far limit: every z past the near limit is kept.
#define DRAW_LIST_WORK_FAR_NONE		INT32_MAX

/// The near limit's shift: a 32-bit distance shifted right by 0 to 31.
#define DRAW_LIST_WORK_SHIFT_MAX	31

/// The halves a work area can be in: one, built again each frame, or two that alternate.
#define DRAW_LIST_WORK_HALVES_MAX	2

/// A word of a table as a mask's bit, and the first count words.
#define DRAW_LIST_WORD_BIT(word)	((uint16_t)(1U << (word)))
/** A mask naming the first count words of a table, bits 0 to count - 1 set. */
#define DRAW_LIST_WORDS_FIRST(count)	((uint16_t)((1U << (count)) - 1U))

/// What opening a window does after the frame's first one was opened as a later one (draw_list_work_window_open).
typedef enum draw_list_work_window_later {
	/// The later window is replaced by the next one opened while it has no command (the default).
	DRAW_LIST_WORK_WINDOW_LATER_REPLACED,
	/// Every window opened after it in the frame is refused.
	DRAW_LIST_WORK_WINDOW_LATER_REFUSES
} draw_list_work_window_later_t;

/// The corner a command of four corners (a distorted sprite or a polygon, ST-013-R3 §7.6, §7.7) starts at
/// (draw_list_work_corners_start).
typedef enum draw_list_work_corners {
	/// As the program gave it, A first (the default).
	DRAW_LIST_WORK_CORNERS_AS_GIVEN,
	/// Its first corner inside its window, of A, B, C and D in that order, the others turned with it so it draws
	/// the same (Janus's vdp1_corners_start_at); with none inside, as given: no rule of the hardware's makes
	/// another corner the better start then.
	DRAW_LIST_WORK_CORNERS_FIRST_INSIDE
} draw_list_work_corners_t;

/// Whether each frame's list starts with a command over the screen, after the head (draw_list_work_close).
typedef enum draw_list_work_clear {
	/// No such command (the default).
	DRAW_LIST_WORK_CLEAR_NONE,
	/// The program's command (clear_words) in the table after the head, its corners over the screen: the frame
	/// buffer drawn over before the frame's commands, in the display modes not in clear_skip_modes.
	DRAW_LIST_WORK_CLEAR_EACH_FRAME
} draw_list_work_clear_t;

/// A record the program keeps until the frame's close (draw_list_work_reserve): draw_list's part at its start, the
/// program's after it, record_bytes in all.
typedef struct draw_list_work_record {
	/// The commands draw_list_work_take had given when it was reserved, and its commands.
	uint16_t taken;
	/** The number of commands the record was reserved for. */
	uint16_t commands;
	/// The points the frame's records before it reserved: where its own start in a buffer the whole frame shares.
	uint16_t points;
	/// Its commands in a row (draw_list_work_part_row): the first and the last entry's number in the half.
	int16_t first;
	/** The number in the half of the last entry of its commands in a row. */
	int16_t last;
	/** The window it was reserved in, by its slot. */
	uint8_t slot;
	/** Whether draw_list_work_record_ready was called for it. */
	uint8_t ready;
	/// Set by the program before draw_list_work_record_ready: its parts start once every part of the records before it is
	/// drawn, for a record that writes what another one of the frame reads or writes. False from draw_list_work_reserve.
	uint8_t alone;
} draw_list_work_record_t;

/// Draws a record's commands: at the close, with draw_list_work_drawn, or, for one draw_list_work_record_ready was called
/// for, in parts (draw_list_work_part_next), called by each SH-2 that is free, the two at once.
typedef void (*draw_list_work_record_draw_t)(void *record);

/// Where a command drawn at the frame's close takes its entry.
typedef enum draw_list_work_end {
	/// The half's last free entry, down: after the ones draw_list_work_take gave.
	DRAW_LIST_WORK_FROM_LAST,
	/// The half's first free entry, up.
	DRAW_LIST_WORK_FROM_FIRST
} draw_list_work_end_t;

/// An entry of the SCU's indirect table: the bytes, where they go and where they come from (SCU User's Manual,
/// Indirect Mode, Figure 2.8: three longwords a transfer, 12 bytes). On the Saturn it is Janus's scu_dma_xfer_t
/// (scu/dma.h, draw_list_work_bus.c asserts it). The source is the bus's address of the table
/// (draw_list_work_bus.h): the Saturn's own; on the PC a test's, so the transfer is 12 bytes there too.
typedef struct draw_list_transfer {
	/** The number of bytes the transfer moves. */
	uint32_t bytes;
	/** The VDP1 VRAM address the transfer writes to. */
	uint32_t destination;
	/** The bus address the transfer reads from (the Saturn's own on the hardware; a test's on the PC). */
	uint32_t source;
} draw_list_transfer_t;

/// A table written with only some of its words: bit n of mask, words[n].
typedef struct draw_list_words {
	/** The 16 words of a command table, as the program gives them. */
	uint16_t words[DRAW_LIST_WORK_TABLE_WORDS];
	/** A bitmask of which words to write: bit n set means words[n] is written. */
	uint16_t mask;
} draw_list_words_t;

/// A window after the first: its user clip and local coordinates, written in its two tables as given (the VDP1 reads
/// the bits each field holds, ST-013-R3 §7.2, p. 112; §7.3, p. 116), and its far limit.
typedef struct draw_list_work_window {
	/** The left edge of the window's user clip, written in its table as given. */
	int16_t clip_left;
	/** The top edge of the window's user clip, written in its table as given. */
	int16_t clip_top;
	/** The right edge of the window's user clip, written in its table as given. */
	int16_t clip_right;
	/** The bottom edge of the window's user clip, written in its table as given. */
	int16_t clip_bottom;
	/** The x offset added to each vertex's coordinates (ST-013-R3 §7.3, p. 117). */
	int16_t local_x;
	/** The y offset added to each vertex's coordinates (ST-013-R3 §7.3, p. 117). */
	int16_t local_y;
	/// In whole units over the near limit, or DRAW_LIST_WORK_FAR_NONE.
	int32_t far;
} draw_list_work_window_t;

/// draw_list's state of a window, in the program's memory (draw_list_work_t's slots): the program doesn't touch it.
typedef struct draw_list_work_slot {
	/** The window's clip, local coordinates and far limit. */
	draw_list_work_window_t window;
	/// The two tables of a window after the first, built when the list closes: the transfers read them until the
	/// list is sent and its transfer has ended.
	uint16_t tables[2][DRAW_LIST_WORK_TABLE_WORDS];
	/// The commands taken now (draw_list_work_take) before the window opened, and the window's commands, taken,
	/// reserved or drawn.
	uint32_t taken;
	/** The number of commands the window has, taken, reserved or drawn. */
	uint32_t commands;
	/// The window's order: entries by their number in the half.
	int16_t first;
	/** The index in the half of the last entry in the window's order. */
	int16_t last;
} draw_list_work_slot_t;

/// The work area. The program keeps it for as long as draw_list uses it, and draw_list reads it at each call: the
/// sizes may change between frames.
typedef struct draw_list_work {
	/// entries_bytes at entries, in halves halves (1 to DRAW_LIST_WORK_HALVES_MAX) of entries_bytes / halves bytes
	/// each, the first at entries: a frame builds in one, the next frame in the next one. An entry n of a half is
	/// at the half's start plus n times entry_bytes, n from 0 at the first entry; the last is the one that starts
	/// in the half last. draw_list counts commands against command_limit, not against the half: a half smaller than
	/// its frames' entries has them past its ends, below its first entry and past its last one, which are the
	/// program's to keep free.
	void *entries;
	/** The total size in bytes of the entries area, divided among halves. */
	uint32_t entries_bytes;
	/** The number of halves the entries area is divided into, 1 to DRAW_LIST_WORK_HALVES_MAX. */
	uint16_t halves;
	/// At least DRAW_LIST_WORK_ENTRY_MIN_BYTES, a multiple of 4: the key and the link are words, and every entry
	/// starts on the longword the halves start on. //? The SCU reading a table from a 2-byte boundary isn't
	/// measured.
	uint16_t entry_bytes;
	/// The words of each command table sent: DRAW_LIST_WORK_TABLE_WORDS, or DRAW_LIST_WORK_READ_WORDS to leave the
	/// 16th as VDP1 VRAM holds it.
	uint16_t sent_words;
	/// The SCU's indirect table: transfers_bytes at transfers, as many transfers as fit whole (a transfer is
	/// sizeof(draw_list_transfer_t), 12 bytes), on the boundary the SCU asks (Janus's scu/dma.h). A frame
	/// with more tables sends the first ones that fit, in the list's order.
	draw_list_transfer_t *transfers;
	/** The size in bytes of the transfers area; as many transfers as fit whole (12 bytes each). */
	uint32_t transfers_bytes;
	/// A frame's commands: taken now, reserved and drawn.
	uint32_t command_limit;
	/// A frame's points: what the program reserves with its commands for the points they are made from, in a buffer
	/// of its own (draw_list_work_reserve).
	uint32_t point_limit;
	/// The shifts draw_list_work_near_set takes, shift_min to shift_max (at most DRAW_LIST_WORK_SHIFT_MAX).
	uint8_t shift_min;
	/** The largest shift draw_list_work_near_set accepts, at most DRAW_LIST_WORK_SHIFT_MAX (31). */
	uint8_t shift_max;
	/// The frame's records: records_bytes at records, as many records of record_bytes (at least
	/// sizeof(draw_list_work_record_t), a multiple of 4) as fit whole, each drawn by record_draw at the close.
	void *records;
	/** The size in bytes of the records area, holding as many records of record_bytes as fit whole. */
	uint32_t records_bytes;
	/** The size in bytes of each record, at least sizeof(draw_list_work_record_t), a multiple of 4. */
	uint16_t record_bytes;
	/** The callback that draws a record's commands at the frame's close. */
	draw_list_work_record_draw_t record_draw;
	/// What a window opened after a later one does.
	draw_list_work_window_later_t window_later;
	/// The corner a command of four corners starts at.
	draw_list_work_corners_t corners;
	/// The command over the screen: its words but the corners (CMDXA to CMDYB, which the close writes with
	/// draw_list_words_screen_cover_set from the first window's local coordinates and clear_width by clear_height),
	/// in the display mode mode, unless clear_skip_modes (clear_skip_count of them) has it: the modes are the
	/// program's numbers.
	draw_list_work_clear_t clear;
	/**
	 * The command table for the screen-clear command, its corners written by draw_list_words_screen_cover_set at
	 * the close.
	 */
	const draw_list_words_t *clear_words;
	/** The width in dots of the screen the clear command covers. */
	uint16_t clear_width;
	/** The height in dots of the clear command over the screen, with clear_width setting its display width. */
	uint16_t clear_height;
	/**
	 * The display mode number the clear command over the screen is written in, unless clear_skip_modes names it.
	 */
	uint16_t mode;
	/** The display mode numbers the clear command over the screen is not written in, clear_skip_count of them. */
	const uint16_t *clear_skip_modes;
	/** How many entries clear_skip_modes holds. */
	uint16_t clear_skip_count;
	/// A window for each slot: the first, then as many after it.
	draw_list_work_slot_t *slots;
	/** How many windows the slots array holds: the first, then as many after it. */
	uint16_t slot_count;
	/// The list's end, written after its last table when it is sent.
	const draw_list_words_t *end;
	/// The SCU's DMA level that sends the list (SCU User's Manual §2: 0 to 2).
	uint8_t dma_level;
} draw_list_work_t;

/// Takes the work area: half 0, the first window with no far limit, no frame open, the near limit 0 until
/// draw_list_work_near_set. Again, it starts over. The sizes (entries_bytes, halves, entry_bytes, transfers_bytes)
/// are read at each frame's first call: a change to them takes effect in the next frame.
///
/// @param work The work area to take: half 0, the first window with no far limit, no frame open, the near limit 0.
///
/// ### Example
/// @code{.c}
/// static uint16_t entries[64 * DRAW_LIST_WORK_ENTRY_MIN_BYTES * DRAW_LIST_WORK_HALVES_MAX
/// 	/ sizeof(uint16_t)];
/// static draw_list_work_t work = {
/// 	.entries = entries, .entries_bytes = sizeof entries, .halves = DRAW_LIST_WORK_HALVES_MAX,
/// 	.entry_bytes = DRAW_LIST_WORK_ENTRY_MIN_BYTES, .sent_words = DRAW_LIST_WORK_TABLE_WORDS,
/// 	.command_limit = 64, .shift_max = DRAW_LIST_WORK_SHIFT_MAX
/// };
/// draw_list_work_init(&work);
/// @endcode
void draw_list_work_init(const draw_list_work_t *work);

/// The near limit: *distance shifted right by shift, read at each call, so a distance the program changes (a
/// perspective) moves it. False, nothing changed, for a shift outside draw_list_work_t's shift_min to shift_max.
///
/// @param distance The distance to read the near limit from, read at each call.
/// @param shift The shift to apply to the distance, from shift_min to shift_max.
/// @return true when the near limit was set, false if the shift was outside the range.
///
/// ### Example
/// @code{.c}
/// static int32_t distance = 256;
/// if (draw_list_work_near_set(&distance, 4)) {
/// 	int32_t near_z = draw_list_work_near_get();
/// }
/// @endcode
bool draw_list_work_near_set(const int32_t *distance, uint32_t shift);
/**
 * Changes the near limit's shift, keeping the distance draw_list_work_near_set last set.
 *
 * @param shift The shift to apply to the distance, from shift_min to shift_max in draw_list_work_t.
 * @return True if the shift was applied, false if it was outside the range.
 *
 * ### Example
 * @code{.c}
 * draw_list_work_near_shift_set(4);
 * @endcode
 */
bool draw_list_work_near_shift_set(uint32_t shift);
/**
 * The current near limit: the distance shifted right by the current shift.
 *
 * @return The near limit as a 32-bit value.
 *
 * ### Example
 * @code{.c}
 * int32_t near_z = draw_list_work_near_get();
 * @endcode
 */
int32_t draw_list_work_near_get(void);

/// The largest z kept in the window at slot, with this near limit: near plus its far limit in whole units, or
/// INT32_MAX without one.
///
/// @param slot The window's slot to read its far limit from.
/// @param near The current near limit in whole units.
/// @return The largest z kept in the window: near plus its far limit in whole units, or INT32_MAX without one.
///
/// ### Example
/// @code{.c}
/// int64_t far_z = draw_list_work_far_get(1, draw_list_work_near_get());
/// @endcode
int64_t draw_list_work_far_get(uint32_t slot, int32_t near);

/// The window the calls are in now, by its slot. Opens the frame: a frame begins with its first call after a close,
/// in the first window.
///
/// @return The current window's slot, opening the frame if it has not begun.
///
/// ### Example
/// @code{.c}
/// uint32_t slot = draw_list_work_window_get();
/// @endcode
uint32_t draw_list_work_window_get(void);

/// A window for the calls that follow. Over a window with no command, it takes its place (a window without commands
/// draws nothing, and its tables aren't sent); after one with commands, it is the next slot's, its tables sent before
/// its first command, its commands sorted alone. False, nothing changed, with no slot left, or after a later window
/// with DRAW_LIST_WORK_WINDOW_LATER_REFUSES.
///
/// @param window The window to open for the calls that follow.
/// @return true when the window was opened, false with no slot left or after a later window with
/// 	        DRAW_LIST_WORK_WINDOW_LATER_REFUSES.
///
/// ### Example
/// @code{.c}
/// draw_list_work_window_t window;
/// draw_list_work_window_screen(&window, 320, 224);
/// window.far = 64;
/// if (!draw_list_work_window_open(&window)) {
/// 	// no slot left or a later window refused
/// }
/// @endcode
bool draw_list_work_window_open(const draw_list_work_window_t *window);

/// A command at z now, in the window open now, from the half's last free entry down: its words, as the entry held
/// them, for the program to write; its key, z less the near limit in whole units. NULL, nothing taken, for a z not
/// past the near limit or past the window's far limit (a cull), with the frame's command_limit reached (a refusal,
/// draw_list_work_refused_get), or after a command drawn from the half's last end (the taken ones are the half's last
/// entries in a row, draw_list_work_place). It goes into its window's order where the close (or
/// draw_list_work_place) reaches it, after what was called before it.
///
/// @param z The command's z in the same units as the near limit.
/// @return The entry's words for the program to write, NULL when culled, past the command limit, or after a command
/// 	        drawn from the half's last end.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t table[DRAW_LIST_WORK_READ_WORDS]; // the program's command table
/// uint16_t *command = draw_list_work_take(128);
/// if (command != NULL) {
/// 	memcpy(command, table, sizeof table); // the words the VDP1 reads
/// }
/// @endcode
uint16_t *draw_list_work_take(int32_t z);

/// Commands drawn at the frame's close, counted now against command_limit in the window open now, and the points
/// they are made from against point_limit: the frame's next record, its draw_list part written, for the program to
/// write its own part in. At the close, in the order they were reserved, the commands taken before each record go into
/// their orders and record_draw draws the record, if it has commands. NULL, nothing counted, past either limit or
/// with no record left: a refusal (draw_list_work_refused_get).
///
/// @param commands How many commands the record will draw.
/// @param points How many points the record is made from.
/// @return The record's draw_list part for the program to write its own part in, NULL past either limit or with no
/// 	        record left.
///
/// ### Example
/// @code{.c}
/// draw_list_work_record_t *record = draw_list_work_reserve(4, 8);
/// if (record != NULL) {
/// 	record->taken = draw_list_work_taken_get();
/// 	// the program writes its own part after the record
/// }
/// @endcode
void *draw_list_work_reserve(uint32_t commands, uint32_t points);

/// The frame's refusals: commands and records past a limit. Until the next frame's first call.
///
/// @return The frame's refusals: commands and records past a limit.
///
/// ### Example
/// @code{.c}
/// if (draw_list_work_refused_get() > 0) {
/// 	// the frame reached its command or record limit
/// }
/// @endcode
uint32_t draw_list_work_refused_get(void);

/// How many commands draw_list_work_take has given in this frame. Until the next frame's first call, the last one's.
///
/// @return How many commands draw_list_work_take has given in this frame.
///
/// ### Example
/// @code{.c}
/// uint32_t taken = draw_list_work_taken_get();
/// draw_list_work_place(taken);
/// @endcode
uint32_t draw_list_work_taken_get(void);

/// The commands draw_list_work_take gave before the taken-th of the frame, into their windows' orders, those not
/// there yet: a program that draws commands at the close (draw_list_work_drawn) calls it first with the count it
/// had when it reserved them, so the order is the calls'.
///
/// @param taken How many commands were taken before the ones to place into their windows' orders.
///
/// ### Example
/// @code{.c}
/// uint32_t taken = draw_list_work_taken_get();
/// draw_list_work_place(taken);
/// @endcode
void draw_list_work_place(uint32_t taken);

/// A command the program reserved, drawn now, at the end of slot's order, with this key: its words, as the entry
/// held them. From the half's last end, after the frame's last draw_list_work_take.
///
/// @param end Which end of the half the command comes from.
/// @param slot The slot to add the command to, at the end of its order.
/// @param key The command's key in whole units.
/// @return The entry's words for the program to write.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t table[DRAW_LIST_WORK_READ_WORDS]; // the program's command table
/// uint16_t *command = draw_list_work_drawn(DRAW_LIST_WORK_FROM_LAST, 0, 100);
/// if (command != NULL) {
/// 	memcpy(command, table, sizeof table); // the words the VDP1 reads
/// }
/// @endcode
uint16_t *draw_list_work_drawn(draw_list_work_end_t end, uint32_t slot, uint16_t key);

/// No part left (draw_list_work_part_next).
#define DRAW_LIST_WORK_PART_NONE	UINT32_MAX

/// The record draw_list_work_reserve gave last is whole in memory, and what it is drawn from stays as it is until the
/// close: it may be drawn from now on, before the close and on the slave SH-2, which is asked to (Janus's cpu/job.h, a
/// job after the ones it has). The records asked for are drawn in the order they were reserved, by record_draw, in
/// parts: at the close the master draws the ones left, its parts beside the slave's, so record_draw runs on both CPUs at
/// once and what it writes outside its commands is its own to keep apart. The slave's cache is purged before each
/// record it hadn't seen. The commands and their order are the same whichever CPU draws a part. From the master.
///
/// @param record The record, the last one draw_list_work_reserve gave.
///
/// ### Example
/// @code{.c}
/// draw_list_work_record_t *record = draw_list_work_reserve(4, 8);
/// if (record != NULL) {
/// 	// the program writes its own part after the record, and then
/// 	draw_list_work_record_ready(record);
/// }
/// @endcode
void draw_list_work_record_ready(void *record);

/// Until every record draw_list_work_record_ready was called for is drawn, by the slave or here: before the program
/// changes what they are drawn from. The frame goes on.
///
/// ### Example
/// @code{.c}
/// extern uint16_t colors[32]; // the records read them
/// draw_list_work_records_finish();
/// colors[0] = 0x7FFF;
/// @endcode
void draw_list_work_records_finish(void);

/// A part of a record, as draw_list_work_part_next gives it.
typedef struct draw_list_work_part {
	/** Its number in the record, from 0. DRAW_LIST_WORK_PART_NONE before the first one is asked for. */
	uint32_t number;
	/** Its place among the frame's parts: draw_list_work's own. */
	uint32_t place;
	/** Whether it is the record's last one. */
	bool last;
} draw_list_work_part_t;

/// In record_draw, the next part of the record this CPU draws: the program divides a record into parts, the same number
/// each time, and draws each one it is given, in three steps: what doesn't need the commands' places, such as which of
/// its commands are drawn; draw_list_work_part_row; and the commands. The commands go into the record's window's order
/// at the close, in the record's place among the frame's calls. The other CPU can be at another part of the record, or
/// of one before it or after it.
///
/// @param record The record being drawn.
/// @param parts Its parts, 1 or more.
/// @param part The part this CPU had, every word of it written, or number DRAW_LIST_WORK_PART_NONE in the first call; then
///   the next one, each given once.
/// @return false: every part is given, and part stays as it was.
///
/// ### Example
/// @code{.c}
/// extern const uint16_t tables[8][DRAW_LIST_WORK_READ_WORDS]; // the program's commands, two a part
/// void record_draw(void *record)
/// {
/// 	draw_list_work_part_t part = { .number = DRAW_LIST_WORK_PART_NONE };
/// 	while (draw_list_work_part_next(record, 4, &part)) {
/// 		int32_t number = draw_list_work_part_row(record, &part, 2);
/// 		for (uint32_t k = 0; k < 2; k++, number++) {
/// 			uint16_t *entry = draw_list_work_entry(number);
/// 			memcpy(entry, tables[part.number * 2 + k], sizeof tables[0]);
/// 			entry[DRAW_LIST_WORK_KEY_WORD] = 100;
/// 			entry[DRAW_LIST_WORK_LINK_WORD] = (uint16_t)(number + 1);
/// 		}
/// 	}
/// }
/// @endcode
bool draw_list_work_part_next(const void *record, uint32_t parts, draw_list_work_part_t *part);

/// The places of a part's commands: entries in a row, after the parts' before it. Called once for each part, it waits
/// until the ones before have theirs: what they did ahead of this call is done. The program writes each entry's table,
/// its key in word DRAW_LIST_WORK_KEY_WORD and, in word DRAW_LIST_WORK_LINK_WORD, the number of the entry after it, its
/// own plus 1: the record's last one is corrected at the close.
///
/// @param record The record being drawn.
/// @param part The part draw_list_work_part_next gave.
/// @param commands How many commands it draws, which may be 0.
/// @return The number of the first one's entry (draw_list_work_entry).
///
/// ### Example
/// @code{.c}
/// extern void *record; // record_draw's
/// extern draw_list_work_part_t part; // draw_list_work_part_next's
/// const int32_t number = draw_list_work_part_row(record, &part, 1);
/// uint16_t *entry = draw_list_work_entry(number);
/// entry[0] = 0x0004; // CMDCTRL, a polygon, and the table's other words
/// entry[DRAW_LIST_WORK_KEY_WORD] = 100;
/// entry[DRAW_LIST_WORK_LINK_WORD] = (uint16_t)(number + 1);
/// @endcode
int32_t draw_list_work_part_row(void *record, const draw_list_work_part_t *part, uint32_t commands);

/// An entry of the half the frame builds in: entry_bytes after the one of the number before.
///
/// @param number The entry's number (draw_list_work_part_row).
/// @return Its words, as it held them.
///
/// ### Example
/// @code{.c}
/// extern int32_t number; // draw_list_work_part_row's
/// uint16_t *entry = draw_list_work_entry(number);
/// @endcode
uint16_t *draw_list_work_entry(int32_t number);

/// Runs a function for each part of a work before it returns: on this CPU, and on the slave too when it isn't drawing
/// records, for what has to be done in the program's call, such as reading a model's points. The slave's cache is
/// purged before, and this CPU's after when the slave ran some. From the master.
///
/// @param run The function: arg, and the part's number, each given once, in any order and two at a time.
/// @param arg Its argument.
/// @param parts How many parts.
///
/// ### Example
/// @code{.c}
/// static uint32_t squares[256];
/// static void squares_make(void *arg, uint32_t part)
/// {
/// 	for (uint32_t k = part * 64; k < (part + 1) * 64; k++) {
/// 		((uint32_t *)arg)[k] = k * k;
/// 	}
/// }
/// void squares_all(void)
/// {
/// 	draw_list_work_parts_run(squares_make, squares, 4);
/// }
/// @endcode
void draw_list_work_parts_run(void (*run)(void *arg, uint32_t part), void *arg, uint32_t parts);

/// Ends the frame: the records drawn (draw_list_work_reserve), the commands taken and not placed into their orders,
/// with DRAW_LIST_WORK_CLEAR_EACH_FRAME the command over the screen in the table after the head, each window sorted
/// (the greatest key first,
/// equal keys in call order), and a transfer for each table, from table DRAW_LIST_WORK_HEAD_TABLE + head_count: the
/// head is head_count tables from DRAW_LIST_WORK_HEAD_TABLE, which the program keeps until the list is sent. Waits
/// for the transfer of the list before (it reads the SCU's table). The next frame builds in the other half.
///
/// @param head The head's words the list starts with.
/// @param head_count How many tables the head holds.
///
/// ### Example
/// @code{.c}
/// extern const draw_list_words_t head; // the program's head table and the mask of its words
/// draw_list_work_close(&head, DRAW_LIST_WORK_HEAD_TABLE);
/// @endcode
void draw_list_work_close(const draw_list_words_t *head, uint16_t head_count);

/// Sends the list the last close made: the head's words and the end's, after its last table, then the transfer of its
/// commands by the SCU's indirect DMA, which ends on its own. A program calls it where VDP1 VRAM may be written (the
/// V-blank-out, before the VDP1 draws). Its cost for libsgl's list of 32 sprites and a cube (a head of two tables, 10
/// words, and END's 15): 1142 cycles of the master SH-2 on the native emulator, r13's chevoz_headless built from
/// c5a28c5f (py sdk/tests/sgl_list_cost.py \<build\>, its row "send 32 sprites and a cube", #624). //? Not measured on
/// the console. Where the cycles go and what could still be cut: #680.
///
/// ### Example
/// @code{.c}
/// // called in the V-blank-out, after draw_list_work_close built the list
/// draw_list_work_send();
/// @endcode
void draw_list_work_send(void);

/// A later window's user clip table, in draw_list_work_window_tables_get().
#define DRAW_LIST_WORK_WINDOW_TABLE_CLIP	0
/// A later window's local coordinates table, in draw_list_work_window_tables_get().
#define DRAW_LIST_WORK_WINDOW_TABLE_LOCAL	1

/// A later window's table as the last close built it, for the program to write the words the VDP1 doesn't read in a
/// user clip or local coordinates command (ST-013-R3 §7.2, p. 112; §7.3, p. 116: it reads CMDCTRL, CMDLINK and the
/// corners), between draw_list_work_close() and draw_list_work_send(). The close writes 0 in them; a program keeps
/// its own data there, or what another library put in the same words.
///
/// @param slot  The window's slot, 1 or more: the first window's tables are the head's.
/// @param table DRAW_LIST_WORK_WINDOW_TABLE_CLIP or DRAW_LIST_WORK_WINDOW_TABLE_LOCAL.
/// @return The table's DRAW_LIST_WORK_TABLE_WORDS words, or NULL when the last close built none for the slot (a
///         window without commands has none, nor a slot past the frame's windows).
///
/// ### Example
/// @code{.c}
/// // called between draw_list_work_close and draw_list_work_send
/// uint16_t *clip = draw_list_work_window_tables_get(1, DRAW_LIST_WORK_WINDOW_TABLE_CLIP);
/// if (clip != NULL)
/// 	clip[6] = 0x1234; // a word the VDP1 doesn't read, the program's own data
/// @endcode
uint16_t *draw_list_work_window_tables_get(uint32_t slot, uint32_t table);

/// A command of four corners, its corners written, in the window at slot, started at the corner draw_list_work_t's
/// corners names: the window's user clip in its local coordinates (ST-013-R3 §7.3, p. 117: the local coordinates are
/// added to each vertex, not to the clip), edges included. False with DRAW_LIST_WORK_CORNERS_FIRST_INSIDE and no
/// corner inside: the command is left as given.
///
/// @param command The command whose corners are written.
/// @param slot The window's slot to read its user clip and local coordinates from.
/// @return true when the command is started at a corner inside the window, false with
/// 	        DRAW_LIST_WORK_CORNERS_FIRST_INSIDE and no corner inside.
///
/// ### Example
/// @code{.c}
/// extern const int32_t z; // in the near limit's units
/// uint16_t *command = draw_list_work_take(z);
/// // after the program wrote the command's corners
/// if ((command != NULL) && !draw_list_work_corners_start(command, 0)) {
/// 	// no corner inside window 0: the command is as the program wrote it
/// }
/// @endcode
bool draw_list_work_corners_start(uint16_t *command, uint32_t slot);

/// A table's words, only those its mask names, in VDP1 VRAM's table number table.
///
/// @param table The VDP1 VRAM table number to write to.
/// @param words The words to write, only those its mask names.
///
/// ### Example
/// @code{.c}
/// static const draw_list_words_t head = {
/// 	{ 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
/// 	  0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
/// 	DRAW_LIST_WORDS_FIRST(DRAW_LIST_WORK_READ_WORDS)
/// };
///
/// draw_list_work_words_write(0, &head);
/// @endcode
void draw_list_work_words_write(uint32_t table, const draw_list_words_t *words);

/// A longword in two of a table's words, from word on: its upper word first, as the VDP1 and the SH-2 read memory
/// (big-endian), both named in the mask.
///
/// @param words The words to set the longword in.
/// @param word The first word of the pair.
/// @param value The longword value, its upper word first.
///
/// ### Example
/// @code{.c}
/// draw_list_words_t words = { 0 };
/// extern const uint32_t source; // the program's longword: CMDSRCA's and CMDSIZE's place
/// draw_list_words_long_set(&words, 4, source); // words 4 and 5, named in the mask
/// @endcode
void draw_list_words_long_set(draw_list_words_t *words, uint32_t word, uint32_t value);

/// The window of a whole screen of width by height dots: its user clip from dot (0, 0) to the last one, (width - 1,
/// height - 1), the local coordinates' origin at its center, (width / 2, height / 2), and no far limit.
///
/// @param window The window to set.
/// @param width The screen's width in dots.
/// @param height The screen's height in dots.
///
/// ### Example
/// @code{.c}
/// static draw_list_work_window_t window;
///
/// draw_list_work_window_screen(&window, 320, 224);
/// @endcode
void draw_list_work_window_screen(draw_list_work_window_t *window, uint16_t width, uint16_t height);

/// A scaled sprite with its zoom point at the upper left drawn over a whole screen of width by height dots, from a
/// window whose local coordinates' origin is (local_x, local_y): its zoom point at the screen's dot (0, 0) in local
/// coordinates, (-local_x, -local_y) (ST-013-R3 §7.3, p. 117: the local coordinates are added to each vertex), and
/// its display width the last dot's, (width - 1, height - 1), since the zoom point at the left draws from XA to
/// XA + XB (Figure 6.2, p. 75). Only those four words, named in the mask; the program gives the others.
///
/// @param words The words to set the four cover words in.
/// @param local_x The window's local coordinates' origin x.
/// @param local_y The window's local coordinates' origin y.
/// @param width The screen's width in dots.
/// @param height The screen's height in dots.
///
/// ### Example
/// @code{.c}
/// draw_list_words_t words = {0};
/// draw_list_words_screen_cover_set(&words, 160, 120, 320, 240);
/// // The four cover words are in words.words, named in words.mask.
/// @endcode
void draw_list_words_screen_cover_set(draw_list_words_t *words, int16_t local_x, int16_t local_y, uint16_t width,
    uint16_t height);

#ifdef __cplusplus
}
#endif

#endif /* !_LAYER2D_DRAW_LIST_WORK_H_ */
