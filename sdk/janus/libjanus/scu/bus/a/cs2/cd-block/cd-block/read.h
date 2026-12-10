/**
 *    Name:         read.h
 *    Description:  Files read from the CD in the background while the game runs (#682): one call starts a read and
 *                  returns at once, and the frame never waits for the drive.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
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
// returns. It never waits for the drive, nor for the CD block's answer to a command (0.33 ms on the native, CD_CMD_LATENCY
// in emu/src/system_bus): those are the waits cd_block_sectors_read() spins in, with every interrupt masked, about 1 ms
// a sector on the console (#392's SAROO run, docs/decisions.md). The CD block's own interrupt would be the natural
// trigger, but with a SAROO no A-Bus interrupt reaches the SH-2 (#288): the timer is the SH-2's own and works on both.
//
// The drive reads up to CD_READ_RANGE_SECTORS of the read's sectors into partition CD_READ_PARTITION of the CD block's
// buffer, and the next range once CD_READ_RANGE_LOW or fewer are left, as codec/stream.h does. A tick takes a sector out
// with one Get Then Delete Sector Data each (a SAROO may give old bytes for a command of several, #392), copies its
// 2,048 bytes from the data port with the CPU, and ends the transfer. The copy is the one long piece of a tick: it runs
// with the CPU's interrupt mask lowered to CD_READ_COPY_LEVEL, so the VDPs' interrupts and the others above that level
// are taken during it, as if the read were an interrupt of that level.
//
// The slice: at most sectors_per_update sectors are taken between two calls of cd_read_update(), which the program
// makes once a frame; the rest wait in the CD block. With CD_READ_SECTORS_PER_UPDATE_DEFAULT and 60 updates a second
// that is 180 sectors a second, more than a 2x drive's 150 (#682 asks for the drive's speed). A game at 30 frames a
// second gets half: 90 a second, as sdk/tests/cd_read's first run on the native read (10-12-2026); it sets 6
// (cd_read_config_set()). The cost of a sector is measured by sdk/tests/cd_read (docs/decisions.md, #682), and
// cd_read_stats_get() gives the ticks and their CPU time.
//
// The drive is one:
//  - While a sound plays from the disc (codec/stream.h), cd_read_start() refuses (CD_READ_ERROR_STREAM), and while a
//    read is queued codec_stream_play() refuses (CODEC_STREAM_ERROR_BUSY): neither cuts the other in silence.
//  - cd_block_sector_read(), cd_block_sectors_read() and what goes through them (fopen's reads, fs_load(), cdfs) wait
//    for the sector being taken, stop the drive, read as they always have, and give the drive back, which reads again
//    what was left of the range (cd_block_read_hook_set()). They wait for the drive, as they always did.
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
/// @brief The sectors the drive is asked for at most at a time, and the ones left when it's asked for the next: the
/// stream's (CODEC_STREAM_SECTORS_AHEAD and _LOW), a third of the CD block's 200 at most.
#define CD_READ_RANGE_SECTORS			64
#define CD_READ_RANGE_LOW			32
/// @brief Sectors taken between two calls of cd_read_update() at most, by default, and the most that may be asked for.
#define CD_READ_SECTORS_PER_UPDATE_DEFAULT	3
#define CD_READ_SECTORS_PER_UPDATE_MAX		64
/// @brief The CPU's interrupt mask while a sector is copied, by default: the CD block's own interrupt's level (SCU
/// external 0 is level 7, SCU User's Manual Table 3.7), so everything the SCU gives a higher level is taken during it.
#define CD_READ_COPY_LEVEL			7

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
	CD_READ_STATE_READING,
	/// Every byte is in the buffer.
	CD_READ_STATE_DONE,
	/// cd_read_cancel() took it back: what is in the buffer is a part of it, bytes long.
	CD_READ_STATE_CANCELLED,
	/// The CD block failed a command (error): what is in the buffer is a part of it, bytes long.
	CD_READ_STATE_FAILED
} cd_read_state_t;

typedef struct cd_read cd_read_t;

/// @brief Called by cd_read_update() once a read has ended: done, cancelled or failed (its state). It may start a read
/// (this one again, or another: one ended and not told yet is then told no more) and cancel one.
typedef void (*cd_read_done_t)(cd_read_t *read, void *work);

struct cd_read {
	/// The program's, set before cd_read_start() and left alone until the read ends:
	/// the file's first sector (cdfs_path_entry_t's starting_fad), the range's first byte from the file's start, its
	/// bytes (more than 0), and where they go.
	fad_t fad;
	uint32_t offset;
	uint32_t length;
	void *buffer;
	/// Called once it ends, or NULL.
	cd_read_done_t done;
	void *work;

	/// Janus's, to read: the bytes in the buffer so far, from its start; the state; and the CD block's status when a
	/// command failed (as cd_block_cmd_* return it) or CD_READ_STATUS_TIMEOUT, else 0.
	volatile uint32_t bytes;
	volatile cd_read_state_t state;
	volatile int32_t error;

	/// Janus's own.
	cd_read_t *next;
};

/// @brief How the reads go. cd_read_config_set() before the first read, or with none queued.
typedef struct cd_read_config {
	/// Sectors taken between two calls of cd_read_update(), 1 to CD_READ_SECTORS_PER_UPDATE_MAX.
	uint8_t sectors_per_update;
	/// The CPU's interrupt mask while a sector is copied, 0 to 15 (15: nothing is taken during the copy).
	uint8_t copy_level;
} cd_read_config_t;

#define CD_READ_CONFIG_DEFAULT { \
	.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_DEFAULT, .copy_level = CD_READ_COPY_LEVEL \
}

/// @brief The reads' figures since the program started: copies of the counts, 44 bytes.
typedef struct cd_read_stats {
	/// Sectors taken, and reads ended by each way.
	uint32_t sectors;
	uint32_t done;
	uint32_t cancelled;
	uint32_t failed;
	/// The timer's ticks, and the commands they sent.
	uint32_t ticks;
	uint32_t commands;
	/// Times the drive was given to another read (cd_block_sectors_read()) and then read on; times it had stopped
	/// with sectors of its range still to come and was asked for them again; and times the partition wasn't as the
	/// reads left it and was read again.
	uint32_t yielded;
	uint32_t resumed;
	uint32_t read_again;
	/// Updates that found the slice all taken: the reads went at the slice's pace, not the drive's.
	uint32_t slice_full;
	/// The FRT's counts the ticks took, from their first line to their last: the CPU time the reads took from the
	/// program, at cpu_frt_count_1ms_get() counts a millisecond. Not in it: the interrupt's entry and exit around each
	/// tick. In it: interrupts above copy_level taken during a copy.
	uint32_t frt;
} cd_read_stats_t;

/// @returns CD_READ_OK, or CD_READ_ERROR_ARGUMENT for a value out of its range or with a read queued.
int32_t cd_read_config_set(const cd_read_config_t *config);

/// @brief Queues the read and returns: its state is CD_READ_STATE_QUEUED or _READING, and bytes 0.
/// @returns CD_READ_OK, CD_READ_ERROR_ARGUMENT, CD_READ_ERROR_STREAM or CD_READ_ERROR_STATE. Refused, the read is left
/// as it was.
int32_t cd_read_start(cd_read_t *read);

/// @brief Takes the read back. A queued one never reads; the one being read stops at the sector it is taking, and the
/// drive stops. Its state is CD_READ_STATE_CANCELLED at once, and cd_read_update() tells its end. A read that isn't
/// queued (ended, or never started) is left as it is.
void cd_read_cancel(cd_read_t *read);

/// @brief Once each frame, in the game's loop: the next slice may be taken, and each read that has ended since the last
/// call is told, its done called in the order they ended. It takes no sector itself: the timer's ticks do.
void cd_read_update(void);

/// @brief Whether a read is queued or being read: the drive is the reads' until it isn't.
bool cd_read_busy(void);

void cd_read_stats_get(cd_read_stats_t *stats);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_READ_H_ */
