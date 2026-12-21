/**
 *    Name:         read.h
 *    Description:  Files read from the CD in the background while the game runs (#682): one call starts a read and
 *                  returns at once, and the frame never waits for the drive.
 *    Version:      0.2.0
 *    Created:      10-12-2026
 *    Modified:     21-12-2026 (0.2.0: stats.late, the compares set again, #715);
 *                  20-12-2026 (0.2.0: the sectors are taken in the frame's idle, a window cd_read_idle() opens, each
 *                  only if its measured cost ends before the next frame, #715);
 *                  10-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief Files read from the CD in the background while the game runs (#682): one call starts a read and returns at
 * once, the sectors are taken in the frame's idle, and the frame never waits for the drive.
 */

#ifndef _JANUS_CD_BLOCK_READ_H_
#define _JANUS_CD_BLOCK_READ_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cd-block/cmd.h>

__BEGIN_DECLS

// How it works. A read is a byte range of a file on the disc, given by the file's first sector (cdfs_path_find()'s
// starting_fad, found while the game loads: that call waits for the drive) and copied into the program's memory. The
// program starts it with cd_read_start(), which returns at once, and asks how far it is (bytes, state) or is told when
// it ends (done, from cd_read_update()). Several reads queue and are read one after another, in the order they were
// started; cd_read_cancel() takes one back, read or not (the fork went the other way).
//
// The work is done by a tick of the master SH-2's free-running timer (its compare B, cpu/frt.h), between the game's own
// work: each tick looks at the CD block's flags, and when the CD block has answered it sends the next command and
// returns. It never waits for the drive, nor for the CD block's answer to a command: those are the waits
// cd_block_sectors_read() spins in, with every interrupt masked. The CD block's own interrupt would be the natural
// trigger, but with a SAROO no A-Bus interrupt reaches the SH-2 (#288): the timer is the SH-2's own and works on both.
// The timer's interrupt is at level 15 (cpu_frt.c), so a tick holds every other interrupt but for the copy below.
//
// The drive reads up to CD_READ_RANGE_SECTORS of the read's sectors into partition CD_READ_PARTITION of the CD block's
// buffer, and the next range once CD_READ_RANGE_LOW or fewer are left, as codec/stream.h does. A tick takes a sector out
// with one Get Then Delete Sector Data each (a SAROO may give old bytes for a command of several, #392), copies its
// 2,048 bytes from the data port with the CPU, and ends the transfer. The copy is the one long piece of a tick: it runs
// with the CPU's interrupt mask lowered to CD_READ_COPY_LEVEL, so the VDPs' interrupts and the others above that level
// are taken during it, as if the read were an interrupt of that level. It is also what a sector costs the master:
// 1,103 us of a tick's time a sector on the console through a SAROO, about half that on the native, which charges the
// A-bus's reads nothing (#715, docs/decisions.md).
//
// The window: a sector is taken only in the program's idle. The program calls cd_read_update() once a frame, at its
// start, and cd_read_idle() once a frame, when the frame's work is handed over and it is about to wait for the next
// frame (after vdp1_sync()). The window opens at cd_read_idle() and ends where the next frame is foretold to start: this
// frame's cd_read_update() and the shortest of the last CD_READ_PERIODS frames, each from an update to the next. A
// sector is begun only if its take ends before then by what a take costs on the machine it runs on: the longest of the
// last ones, measured from its Get Then Delete Sector Data to its copy's end. So the reads neither delay the frame's
// work nor its next start, on the native or on a console, whatever a sector costs there; what doesn't fit waits in the
// CD block for the next window. A program that never calls cd_read_idle() has its window from cd_read_update(): the
// reads then come before its work and push it later (#715: three sectors at 1.1 ms each before the frame's work took
// every frame of a console to two fields). There is no window until a frame's length has been measured with the timer
// running (the frame after the first read is started, or after the reads stopped and the timer with them), and before
// a take's cost is measured a window takes one sector.
//
// At most sectors_per_update sectors are taken between two calls of cd_read_update(): CD_READ_SECTORS_PER_UPDATE_DEFAULT
// keeps a 2x drive's 150 sectors a second (2.5 a frame) at 60 frames a second; a game at 30 sets 6 (cd_read_config_set());
// one that gives the reads all of its idle sets CD_READ_SECTORS_PER_UPDATE_MAX. cd_read_stats_get() gives the ticks,
// their CPU time and the cost the windows use, and sdk/tests/cd_read measures them.
//
// The drive is one:
//  - While a sound plays from the disc (codec/stream.h), cd_read_start() refuses (CD_READ_ERROR_STREAM), and while a
//    read is queued codec_stream_play() refuses (CODEC_STREAM_ERROR_BUSY): neither cuts the other in silence.
//  - cd_block_sector_read(), cd_block_sectors_read() and what goes through them (fopen's reads, fs_load(), cdfs) wait
//    for the sector being taken, stop the drive, read as they always have, and give the drive back, which reads again
//    what was left of the range (cd_block_read_hook_set()). They wait for the drive, as they always did, and the
//    frame's window closes.
//  - The rest of the CD block must be left alone while a read is queued: the CD's audio (cd_block_cdda_play()),
//    cd_block_init(), and every cd_block_cmd_* call (the tick's commands would cross them). If one does, the read
//    finds its partition not as it left it and reads the range again (stats.read_again), or fails.
//
// What a read needs of the program: its buffer, length bytes, untouched until the read ends; and the FRT counting from
// the CPU's clock, as Janus starts it (cpu_frt_init() with a divisor; not CPU_FRT_CLOCK_DIV_RISING_EDGE). The master
// calls these functions, never an interrupt handler or the slave.

/// @brief The CD block's filter and partition the reads go to: the one before codec/stream.h's 23, and not the 0 of
/// cd_block_sectors_read().
#define CD_READ_PARTITION			22
/// @brief The sectors the drive is asked for at most at a time: the stream's (CODEC_STREAM_SECTORS_AHEAD), a third of
/// the CD block's 200 at most.
#define CD_READ_RANGE_SECTORS			64
/// @brief The sectors left in the partition when the drive is asked for the next range: the stream's
/// (CODEC_STREAM_SECTORS_LOW).
#define CD_READ_RANGE_LOW			32
/// @brief Sectors taken between two calls of cd_read_update() at most, by default: a 2x drive's 150 a second is 2.5 a
/// frame at 60 frames a second.
#define CD_READ_SECTORS_PER_UPDATE_DEFAULT	3
/// @brief The most sectors_per_update may be: a range's.
#define CD_READ_SECTORS_PER_UPDATE_MAX		64
/// @brief The CPU's interrupt mask while a sector is copied, by default: the CD block's own interrupt's level (SCU
/// external 0 is level 7, SCU User's Manual Table 3.7), so everything the SCU gives a higher level is taken during it.
#define CD_READ_COPY_LEVEL			7
/// @brief The frames whose length foretells the next frame's start: the shortest of the last ones, so a frame that took
/// longer (a field missed) doesn't move the window's end past the next frame's start.
#define CD_READ_PERIODS				4

/// @brief The call did what it was asked.
#define CD_READ_OK			0
/// @brief A read with no buffer or no length, a configuration out of its range, or a read already queued.
#define CD_READ_ERROR_ARGUMENT		(-1)
/// @brief A sound plays from the disc (codec/stream.h): the drive is the stream's.
#define CD_READ_ERROR_STREAM		(-2)
/// @brief The CD block isn't initialized (cd_block_init()), or the FRT doesn't count the CPU's clock.
#define CD_READ_ERROR_STATE		(-3)

/// @brief A read's error when a sector's data never came after Get Then Delete Sector Data (DRDY), or the CD block
/// didn't answer a command (CMOK) in 200 ms: the value cd-block_init.c's reads give for the same wait.
#define CD_READ_STATUS_TIMEOUT		0xAA

/// @brief Where a read is. Once it has ended (DONE, CANCELLED or FAILED) it stays so, and may be started again.
typedef enum cd_read_state {
	/// Never started.
	CD_READ_STATE_IDLE,
	/// Waiting for the reads before it.
	CD_READ_STATE_QUEUED,
	/// Its sectors are being taken.
	CD_READ_STATE_READING,
	/// Every byte is in the buffer.
	CD_READ_STATE_DONE,
	/// cd_read_cancel() took it back: what is in the buffer is a part of it, bytes long.
	CD_READ_STATE_CANCELLED,
	/// The CD block failed a command (error): what is in the buffer is a part of it, bytes long.
	CD_READ_STATE_FAILED
} cd_read_state_t;

/// @brief A read: the program's part, set before cd_read_start(), and Janus's.
typedef struct cd_read cd_read_t;

/// @brief Called by cd_read_update() once a read has ended: done, cancelled or failed (its state). It may start a read
/// (this one again, or another: one ended and not told yet is then told no more) and cancel one.
typedef void (*cd_read_done_t)(cd_read_t *read, void *work);

/// @brief A read. The program sets fad to work before cd_read_start() and leaves them alone until the read ends;
/// bytes, state and error are Janus's, for the program to read; next is Janus's own.
struct cd_read {
	/// The file's first sector (cdfs_path_entry_t's starting_fad).
	fad_t fad;
	/// The range's first byte, from the file's start.
	uint32_t offset;
	/// The range's bytes, more than 0.
	uint32_t length;
	/// Where they go.
	void *buffer;
	/// Called once it ends, or NULL.
	cd_read_done_t done;
	/// Given to done as its work.
	void *work;

	/// The bytes in the buffer so far, from its start.
	volatile uint32_t bytes;
	/// Where the read is.
	volatile cd_read_state_t state;
	/// The CD block's status when a command failed (as cd_block_cmd_* return it) or CD_READ_STATUS_TIMEOUT, else 0.
	volatile int32_t error;

	/// Janus's own: the next read queued.
	cd_read_t *next;
};

/// @brief How the reads go. cd_read_config_set() before the first read, or with none queued.
typedef struct cd_read_config {
	/// Sectors taken between two calls of cd_read_update() at most, 1 to CD_READ_SECTORS_PER_UPDATE_MAX: a cap on
	/// the window, which is what keeps the frame.
	uint8_t sectors_per_update;
	/// The CPU's interrupt mask while a sector is copied, 0 to 15 (15: nothing is taken during the copy).
	uint8_t copy_level;
} cd_read_config_t;

/// @brief The configuration a program has with no cd_read_config_set().
#define CD_READ_CONFIG_DEFAULT { \
	.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_DEFAULT, .copy_level = CD_READ_COPY_LEVEL \
}

/// @brief The reads' figures since the program started: copies of the counts, 56 bytes.
typedef struct cd_read_stats {
	/// Sectors taken.
	uint32_t sectors;
	/// Reads ended done.
	uint32_t done;
	/// Reads ended cancelled.
	uint32_t cancelled;
	/// Reads ended failed.
	uint32_t failed;
	/// The timer's ticks.
	uint32_t ticks;
	/// The commands the ticks sent.
	uint32_t commands;
	/// Times the drive was given to another read (cd_block_sectors_read()) and then read on.
	uint32_t yielded;
	/// Times the drive had stopped with sectors of its range still to come and was asked for them again.
	uint32_t resumed;
	/// Times the partition wasn't as the reads left it and was read again.
	uint32_t read_again;
	/// Updates that found the reads waiting for a window, with the last one's time or sectors all taken: the reads
	/// went at the window's pace, not the drive's.
	uint32_t slice_full;
	/// The FRT's counts the ticks took, from their first line to their last: the CPU time the reads took from the
	/// program, at cpu_frt_count_1ms_get() counts a millisecond. Not in it: the interrupt's entry and exit around each
	/// tick. In it: interrupts above copy_level taken during a copy.
	uint32_t frt;
	/// Windows opened.
	uint32_t windows;
	/// A sector's take as the windows count it now, in the FRT's counts (0 before the first).
	uint32_t cost;
	/// Times the timer's compare was found passed once written (FRC had reached it while it was set) and was set
	/// again further on: one written late would come a turn of FRC later, 19.5 ms at phi/8 in 320 mode.
	uint32_t late;
} cd_read_stats_t;

/// @brief Sets how the reads go, for the reads started from then on.
///
/// @returns CD_READ_OK, or CD_READ_ERROR_ARGUMENT for a value out of its range or with a read queued.
///
/// @param config The sectors a window takes at most and the mask while a sector is copied.
///
/// ### Example
/// @code{.c}
/// // A game at 30 frames a second: a 2x drive's sectors are 5 a frame
/// cd_read_config_t config = CD_READ_CONFIG_DEFAULT;
/// config.sectors_per_update = 6;
/// (void)cd_read_config_set(&config);
/// @endcode
int32_t cd_read_config_set(const cd_read_config_t *config);

/// @brief Queues the read and returns: its state is CD_READ_STATE_QUEUED or _READING, and bytes 0.
///
/// @returns CD_READ_OK, CD_READ_ERROR_ARGUMENT, CD_READ_ERROR_STREAM or CD_READ_ERROR_STATE. Refused, the read is left
/// as it was.
///
/// @param read The read: its fad, offset, length, buffer, done and work set, the rest Janus's. It stays the program's
/// to keep, untouched, until it has ended.
///
/// ### Example
/// @code{.c}
/// extern uint8_t buffer[1400 * 2352]; // the program's own, the file's length in whole sectors
/// extern void level_ready(cd_read_t *read, void *work); // the program's own, called when it ends
/// static cd_read_t level;
/// extern cdfs_path_entry_t entry;	// cdfs_path_find("COURSE1.BIN", &entry) while the game loaded
/// level = (cd_read_t){ .fad = entry.starting_fad, .length = entry.size, .buffer = buffer, .done = level_ready };
/// if (cd_read_start(&level) != CD_READ_OK) {
/// 	// CD_READ_ERROR_STREAM: a sound plays from the disc
/// }
/// @endcode
int32_t cd_read_start(cd_read_t *read);

/// @brief Takes the read back. A queued one never reads; the one being read stops at the sector it is taking, and the
/// drive stops. Its state is CD_READ_STATE_CANCELLED at once, and cd_read_update() tells its end. A read that isn't
/// queued (ended, or never started) is left as it is.
///
/// @param read The read to take back.
///
/// ### Example
/// @code{.c}
/// extern cd_read_t left_course, right_course; // the program's own, filled as cd_read_start's example
/// // The fork went the other way: the other course is read instead
/// cd_read_cancel(&left_course);
/// (void)cd_read_start(&right_course);
/// @endcode
void cd_read_cancel(cd_read_t *read);

/// @brief Once each frame, at its start (the top of the game's loop): the window closes, the frame's length is
/// measured, and each read that has ended since the last call is told, its done called in the order they ended. It
/// takes no sector itself: the timer's ticks do, in the window cd_read_idle() opens.
///
/// ### Example
/// @code{.c}
/// extern void game_update(void); // the program's own
/// extern void game_draw(void); // the program's own
///
/// while (true) {
/// 	cd_read_update();	// the frame begins
/// 	game_update();
/// 	game_draw();
/// 	vdp1_sync();
/// 	cd_read_idle();		// its work handed over: the reads take the rest of the frame
/// 	vdp1_sync_wait();
/// }
/// @endcode
void cd_read_update(void);

/// @brief Once each frame, when its work is handed over and the program is about to wait for the next frame (after
/// vdp1_sync(), before vdp1_sync_wait()): the window opens, and the reads take sectors until the next frame's start as
/// the last frames foretell it, each only if its measured cost ends before then. Without it the window opens at
/// cd_read_update(), before the frame's work.
///
/// ### Example
/// @code{.c}
/// extern void game_draw(void); // the program's own
/// game_draw();
/// vdp1_sync();
/// cd_read_idle();
/// vdp1_sync_wait();
/// @endcode
void cd_read_idle(void);

/// @brief Whether a read is queued or being read: the drive is the reads' until it isn't.
///
/// @returns True while a read is queued, being read, or the drive is being let go after one.
///
/// ### Example
/// @code{.c}
/// #include <codec/stream.h>
///
/// extern codec_stream_file_t file; // from codec_stream_file_open
/// extern codec_stream_play_t play; // how to play it
/// if (!cd_read_busy()) {
/// 	(void)codec_stream_play(&file, &play);
/// }
/// @endcode
bool cd_read_busy(void);

/// @brief Copies the reads' figures.
///
/// @param stats Where they are copied.
///
/// ### Example
/// @code{.c}
/// cd_read_stats_t stats;
/// cd_read_stats_get(&stats);
/// const uint32_t us = (uint32_t)((uint64_t)stats.frt * 1000 / cpu_frt_count_1ms_get());	// the CPU they took
/// @endcode
void cd_read_stats_get(cd_read_stats_t *stats);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_READ_H_ */
