/**
 *    Name:         read.h
 *    Description:  Files read from the CD in the background while the game runs (#682): one call starts a read and
 *                  returns at once, and the frame never waits for the drive.
 *    Version:      0.9.0
 *    Created:      10-12-2026
 *    Modified:     29-12-2026 (0.9.0: the reads and a streamed sound go on together where the sound asks for it
 *                  (codec/stream.h's shared), #1224);
 *                  29-12-2026 (0.8.0: a range past the disc's lead-out refused, CD_READ_ERROR_RANGE, #1179);
 *                  28-12-2026 (0.7.0: the VDP2's and the VDP1's memory as a read's buffer; the frame buffer refused,
 *                  #1120);
 *                  24-12-2026 (0.6.1: a whole tick runs at copy_level, #996);
 *                  24-12-2026 (0.6.0: cd_read_wait() and cd_read_release(), #994);
 *                  23-12-2026 (0.5.2: no sector is under way at a VBLANK-IN; stats.blank, #982);
 *                  23-12-2026 (0.5.1: a tick's steps leave the V-blank-in interrupt in, #982);
 *                  21-12-2026 (0.5.0: the reads' priority, and cut; stats.before, .aside, .held and .behind; sound
 *                  RAM as a read's buffer, #943);
 *                  21-12-2026 (0.4.0: cd_read_idle()'s window ends at the V blank the program waits for, whatever the
 *                  last frames' lengths; CD_READ_STARVED_US and stats.starved, a sector with no window for a read
 *                  that had none, #940);
 *                  21-12-2026 (0.3.0: a sector is copied by the SH-2's DMAC while the program runs: cd_read_config_t's
 *                  copy, stats.dma, .cpu, .transfer and .master, #925);
 *                  21-12-2026 (0.2.0: stats.late, the compares set again, #715);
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
// it ends (done, from cd_read_update()). Several reads queue and are read one after another: the ones of the highest
// priority first, and those of one priority in the order they were started. cd_read_cancel() takes one back, read or
// not (the fork went the other way).
//
// The order (#943): a read started while one of a lower priority is under way goes before what is left of that one. By
// default the drive isn't stopped for it: the read under way ends the range it asked of the drive, and never takes more
// than CD_READ_RANGE_SECTORS sectors (0.4 s of a 2x drive) once the other waits. With cut set the other waits for the
// sector being taken alone, and the drive is stopped. The read under way is then set aside: its bytes stay, its state is
// still CD_READ_STATE_READING, and it goes on from there when nothing goes before it. What had come of it to the CD
// block's buffer and wasn't taken is read again, and each change of read is a seek of the drive, there and back. Nothing
// makes sure that a low read ends: it waits for as long as higher ones are started. stats.before and stats.aside count
// the reads that went first and those set aside, and stats.held and stats.behind say how long each kind waited.
//
// The work is done by a tick of the master SH-2's free-running timer (its compare B, cpu/frt.h), between the game's own
// work: each tick looks at the CD block's flags, and when the CD block has answered it sends the next command and
// returns. It never waits for the drive, nor for the CD block's answer to a command: those are the waits
// cd_block_sectors_read() spins in, with every interrupt masked. The CD block's own interrupt would be the natural
// trigger, but with a SAROO no A-Bus interrupt reaches the SH-2 (#288): the timer is the SH-2's own and works on both.
// The timer's interrupt is at level 15 (cpu_frt.c), but a tick's steps run with the mask at CD_READ_COPY_LEVEL, as if the
// read were an interrupt of that level: every interrupt above it is taken during them, the V-blank-in's in time to write
// VBE (#977, #982), and an H-blank-in's, a timer's or the sound request's within its line (#996). What is left at level
// 15 is a tick's entry and the setting of the next. An H-blank-in handler came 828 cycles late at worst during a read, 31
// us, a quarter of a line or more in 7 or 8 of 1,000, and 144 with no read (sdk/tests/cd_read_hblank.py, on the native).
// //? Not measured on the console. A tick that finds it stopped a handler above that level is put off until the handler
// ends, half a millisecond at most.
//
// The drive reads up to CD_READ_RANGE_SECTORS of the read's sectors into partition CD_READ_PARTITION of the CD block's
// buffer, and the next range once CD_READ_RANGE_LOW or fewer are left, as codec/stream.h does. A tick takes a sector out
// with one Get Then Delete Sector Data each (a SAROO may give old bytes for a command of several, #392), its 2,048
// bytes are copied from the data port, and the transfer is ended.
//
// The copy is the SH-2's own DMAC's (#925): a tick starts channel CD_READ_DMAC_CHANNEL on the sector and returns, and a
// later one finds it ended, drops the buffer's lines from the master's cache and ends the transfer. The master runs the
// program meanwhile. The DMAC takes the bus for a word at a time (cycle-steal), so what runs from the cache goes on, and
// a load that misses it or a store waits for the word under way. The buffer may be in either work RAM, the cartridge,
// sound RAM, the VDP2's VRAM or colour RAM, or the VDP1's VRAM (both below); not in the VDP1's frame buffer.
// The CPU copies the sector itself, in the tick, where the DMAC can't: a buffer in the cache used as RAM, the channel
// or the DMAC taken by the program, the sector after one whose transfer was halted (an NMI, an address error); or
// where the program asks for it (cd_read_config_t's copy). stats.dma and stats.cpu count each. The CPU's copy is the
// one long piece of a tick. With it a sector
// cost the master 1,103 us of a tick's time on the console through a SAROO, about half that on the native, which
// charges the A-bus's reads nothing (#715, docs/decisions.md). //? With the DMAC's it isn't measured on the console:
// stats.master is the master's time a sector and stats.transfer the DMAC's.
//
// With the DMAC's copy no sector is begun that would still be under way at a VBLANK-IN, whatever the window: it waits until the blank has gone
// by. The DMAC's words make each access of the V-blank-in handler wait, and it came too late to change the VDP1's frame
// buffer: 27 of 81 frames took a field more on the console (#982). The blank is the one vdp_sync.c's handler sees: a
// program that takes the V-blank-in vector for itself hasn't this. stats.blank counts the blanks that found one.
//
// Sound RAM as the buffer (from 0x25A00000, #943) is the DMAC's to write as any other, though the SCSP and the 68000 use
// it meanwhile:
//  - The SCSP gives its memory out an access at a time: to its sound generator and DSP first, then the refresh, its own
//    DMA, the main CPU, and the 68000 last (ST-077-R2 3.2, p. 20); an access of the main CPU's waits until its turn is
//    over (3.1, caution (2), p. 19). A word the DMAC writes is an external bus cycle as one the CPU writes, and the
//    DMAC's next read waits for its end (SH7604 7.11.2, p. 211), so the SCSP can't tell them apart.
//  - It is read and written in 16-bit units (caution (1), p. 19): the DMAC and the CPU's copy write words, and so does a
//    sector only partly the read's. A word only half the read's, where the buffer or the length is odd, is written with
//    the other byte it had: nothing else may be writing that one.
//  - Caution (2) asks for no long run of accesses, for the waits they make: between two writes of a sector's comes the
//    data port's read, with either copy, and with the DMAC's the bus goes back to the CPU as well.
//  - Its writes are the slowest: 18.5 cycles a word on the console, the CPU's (#117), so 0.7 ms of the bus a sector,
//    whoever copies it. The windows count what a sector costs there apart from the other memories. //? The DMAC's writes
//    there aren't measured on the console; CD_READ_COPY_CPU is the way back.
//
// The VDP2's and the VDP1's memory as the buffer (#1120). The DMAC writes words, as anywhere, and so does the CPU's copy
// of a whole sector; a sector only partly the read's, or for an odd address, goes by memcpy() in VRAM, which takes bytes
// (ST-058-R2 1.2, p. 3; ST-013-R3 p. 19), so the byte beside an odd end isn't touched, and in words in
// colour RAM, which takes no bytes (ST-058-R2 1.2, p. 3): there, as in sound RAM, the other byte of a word half the
// read's is written back, and nothing else may be writing that one. What a take costs in the VDPs' memories is counted
// apart from the work RAMs' and sound RAM's. The program's own writes meet no register or address of the read's: it may
// write anywhere outside the buffer during one, from its frame or from a handler, the same bank included.
//
// The VDP2's VRAM (from 0x25E00000):
//  - While the screen is shown, the CPU's and the DMAC's access waits for a timing of the bank's cycle pattern that is the
//    CPU's (ST-058-R2 3.3, p. 35); in a bank with none, for a blanking (on the console, sdk/tests/bus_timing, #228).
//    Janus starts every bank with none (vdp2_vram_cycp_clear()), so a bank no screen uses has none unless the program gives
//    it some: VDP2_VRAM_CYCP_CPU_RW with vdp2_vram_cycp_bank_set(). In a VRAM split in two halves a CPU timing in one takes
//    the read the other half has at the same timing (#348): vdp2_access_halves_fill() leaves those out. With the display
//    off, and in the blankings, nothing waits.
//  - A word the DMAC writes there holds the bus until the VDP2 takes it, so the program's own loads and stores wait too.
//    //? How long, and how long a sector takes a bank with and without CPU timings, isn't measured with the DMAC on the
//    console; the native gives a transfer of the DMAC's no time, so there a read costs what one into work RAM costs. The
//    windows measure the take where it runs; CD_READ_COPY_CPU is the way back.
//  - A screen that shows the buffer shows it as it comes, a sector at a time.
// Colour RAM (from 0x25F00000) may be read into too: an access while the screen is shown may disturb the picture
// (ST-058-R2 1.2, p. 3).
// The VDP1's VRAM (from 0x25C00000): an access while the VDP1 draws waits for it, and its drawing for the access, more than
// 10 cycles at times, so the manual asks for the CPU's accesses when it doesn't draw (ST-013-R3 p. 19). A read takes many
// frames: it goes beside the drawing, which may end later. //? Not measured on the console. The buffer must be no table
// the VDP1 is drawing from, and none vdp1_sync() writes (the texture region is free for it,
// vdp1_vram_partitions_get()).
// The VDP1's frame buffer and what follows it to its registers (0x25C80000 to 0x25CFFFFF) is refused: cd_read_start()
// gives CD_READ_ERROR_ARGUMENT, for the VDP1 swaps it at each change and a read takes many frames.
//
// The window: a sector is taken only in the program's idle. The program calls cd_read_update() once a frame, at its
// start, and cd_read_idle() once a frame, when the frame's work is handed over and it is about to wait for the next
// frame (after vdp1_sync()). The window opens at cd_read_idle() and ends where the program's wait does:
//  - The program waits for the V blank when most of its last CD_READ_PERIODS frames, each from an update to the next,
//    were a whole number of fields long. Its wait ends a whole number of fields after its cd_read_update(), so the
//    window ends at the first of those after cd_read_idle(), at 50 or 60 Hz, however long the last frames were (#940:
//    a frame of two fields after one of one had no window, for as long as they alternated). If the program goes on
//    waiting past it, as one held at 30 frames a second does, the window goes on to the next, a millisecond later; no
//    sector is begun that would be under way at any of them.
//  - A program that doesn't wait for the V blank: at this frame's cd_read_update() and the shortest of those frames.
// A sector is begun only if its take ends before then by what a take costs on the machine it runs on: the longest of
// the last ones, measured from its Get Then Delete Sector Data to its copy's end. So the reads neither delay the
// frame's work nor its next start, on the native or on a console, whatever a sector costs there; what doesn't fit waits
// in the CD block for the next window. A program that never calls cd_read_idle() has its window from cd_read_update(),
// as long as the shortest of the last frames: the reads then go beside its work and slow it by the ticks and by what
// the DMAC takes of the bus, which is what a game with less idle than a sector's take needs (with the CPU's copy they
// pushed the work later: three sectors at 1.1 ms each before it took every frame of a console to two fields, #715).
// There is no window until a frame's length has been measured with the timer running (the frame after the first read
// is started, or after the reads stopped and the timer with them), and before a take's cost is measured a window takes
// one sector.
//
// A read that has had no sector for CD_READ_STARVED_US because no window had room for one takes one from the next
// cd_read_update(), beside the frame's work (#940): a program with no idle to give slows its reads, it doesn't stop
// them. stats.starved counts those sectors.
//
// At most sectors_per_update sectors are taken between two calls of cd_read_update(): CD_READ_SECTORS_PER_UPDATE_DEFAULT
// keeps a 2x drive's 150 sectors a second (2.5 a frame) at 60 frames a second; a game at 30 sets 6 (cd_read_config_set());
// one that gives the reads all of its idle sets CD_READ_SECTORS_PER_UPDATE_MAX. cd_read_stats_get() gives the ticks,
// their CPU time and the cost the windows use, and sdk/tests/cd_read measures them.
//
// A program that can't go on without a read's data waits with cd_read_wait(), and not with a loop of its own over the
// read's state (#994): the read ends in a tick, so a loop may see it ended before any cd_read_update() has told it, and a
// struct that goes away then (one on the function's stack) stays in Janus's list. It has no frame to keep meanwhile, so
// the sectors are taken as they come, with no window and past sectors_per_update.
//
// The disc's end (#1179). A range with a sector at the lead-out or past it is refused, CD_READ_ERROR_RANGE: the drive
// stops there, and the read would wait for sectors that never come. The lead-out is the last longword of the drive's TOC
// (cd_block_toc_get()). cd_block_init() reads it, in a program that has background reads; cd_read_start() reads it again
// only with no read queued and once the disc may be another, and then waits for it: a command and 408 bytes through the
// data port, over a field's last 300 us on the native (sdk/tests/cd_read, the disc alt). Where the TOC can't be read or
// gives no lead-out, nothing is refused. The tracks before the lead-out count as the disc's, audio ones too.
//? What a console's CD block answers to a play that passes the lead-out isn't measured, nor whether a SAROO's TOC has
// its image's lead-out; the native emulator stops at it (saturn-chevoz spec/cdblock/play.md). The blocking reads aren't
// refused: cd_block_sector_read(), cd_block_sectors_read(), cd_block_bytes_read() and what goes through them (fopen's
// reads, fs_load(), cdfs) return CD_BLOCK_ERROR_TIMEOUT once 900 fields pass with no sector, about 15 s at 60 Hz, with
// the display off too: the fields are then the V counter's (vdp2_tvmd_vblank_get(), #416, #1197),
// with a Stunner's latch on as well (#1199). While a sound plays they are the stream's and counted by the FRT. A stream (codec/stream.h)
// takes its range from the file's directory entry: only an image cut short of it reaches the lead-out, and the stream
// then asks the drive again and again, with no error.
//
// The drive is one:
//  - While a sound plays from the disc (codec/stream.h) with no buffer of the program's for it, cd_read_start() refuses
//    (CD_READ_ERROR_STREAM), and while a read is queued codec_stream_play() refuses (CODEC_STREAM_ERROR_BUSY): neither
//    cuts the other in silence.
//  - A sound given a buffer to read ahead into (codec_stream_config_t's shared) reads it with these reads, and both go
//    on (#1224). Its reads are of a priority above every other: when what it has ahead comes down to its mark it asks
//    for what fills its buffer, and goes first; the rest of the time the drive is the program's. So there is one queue,
//    and what follows holds for it:
//     - cd_read_update() once a frame and, for a program whose frame has some idle, cd_read_idle(): the sound's sectors
//       are taken in the same window as the others and count in sectors_per_update.
//     - cd_read_busy() is true while the sound reads, and cd_read_config_set() is refused then: configure before the
//       sound plays.
//     - cd_read_stats_get()'s figures have the sound's reads in them. held is the longest the sound waited for a read
//       of the program's under way, and behind the longest one of the program's waited for the drive after others went
//       before it, the sound's among them.
//     - A blocking read (cd_block_sectors_read() and what goes through it) is a read of the queue too, before the
//       program's, and the sound goes on while it is waited for, as while cd_read_wait() waits.
//     - What the rest of the CD block must not do while a read is queued, it must not do while such a sound plays.
//  - cd_block_sector_read(), cd_block_sectors_read() and what goes through them (fopen's reads, fs_load(), cdfs) wait
//    for the sector being taken, stop the drive, read as they always have, and give the drive back, which reads again
//    what was left of the range (cd_block_read_hook_set()). They wait for the drive, as they always did, and the
//    frame's window closes.
//  - The rest of the CD block must be left alone while a read is queued: the CD's audio (cd_block_cdda_play()),
//    cd_block_init(), and every cd_block_cmd_* call (the tick's commands would cross them). If one does, the read
//    finds its partition not as it left it and reads the range again (stats.read_again), or fails.
//
// What a read needs of the program:
//  - Its buffer, length bytes, untouched until the read ends. The slave's cache isn't the master's: a slave that reads
//    the buffer purges its lines first (cpu_cache_area_purge()), as after anything the master writes.
//  - The FRT counting from the CPU's clock, as Janus starts it (cpu_frt_init() with a divisor; not
//    CPU_FRT_CLOCK_DIV_RISING_EDGE).
//  - The master's DMAC channel CD_READ_DMAC_CHANNEL left alone while a read is queued (Janus's own transfers are on
//    channel 0), and its DMAC on: cpu_dmac_disable() halts a sector's transfer, which is then read again.
//  - No SCU DMA between the A-bus and the B-bus (the cartridge to VRAM or sound RAM) while a read is queued: the
//    processors may not touch either bus during one, the console may hang (SCU bulletin No. 08), and the ticks read the
//    CD block, which is on the A-bus. That holds for the CPU's copy as well.
//  - The master calls these functions, never an interrupt handler or the slave.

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
/// @brief The CPU's interrupt mask during a read's ticks, by default: the CD block's own interrupt's level (SCU
/// external 0 is level 7, SCU User's Manual Table 3.7), so everything the SCU gives a higher level is taken during it.
#define CD_READ_COPY_LEVEL			7
/// @brief The channel of the master's DMAC that copies the sectors: Janus's own transfers and clears are on channel 0,
/// which goes first when both have a word to move (cpu_dmac_enable()'s priority).
#define CD_READ_DMAC_CHANNEL			1
/// @brief cd_read_config_t's copy: the master's DMAC copies the sectors, and the CPU those it can't.
#define CD_READ_COPY_DMA			0
/// @brief cd_read_config_t's copy: the CPU copies every sector, and channel CD_READ_DMAC_CHANNEL is the program's.
#define CD_READ_COPY_CPU			1
/// @brief The frames whose length foretells the next frame's start. When most of them are whole fields the program waits
/// for the V blank, and its next frame starts at one; else the shortest of them says, so a frame that took longer
/// doesn't move the window's end past the next frame's start.
#define CD_READ_PERIODS				4
/// @brief The time a read may go with no sector for want of a window, in microseconds: the first cd_read_update() after
/// it lets it take one with none. That is every fourth frame at 60 frames a second, every second one at 30 and every
/// one under 17: 15 sectors a second at most, a tenth of a 2x drive's, so eight sectors come in about half a second. A
/// time and not a count of updates, which would leave the slowest programs with the least. It costs the program a
/// sector's stats.master each time: 1.1 ms on the console with the CPU's copy (#715), under 2 % of four frames. //? With
/// the DMAC's copy, a part of that, not measured on the console.
#define CD_READ_STARVED_US			60000

/// @brief cd_read_t's priority: a read that can wait for the others (a sound's samples, a level further on).
#define CD_READ_PRIORITY_LOW			(-1)
/// @brief cd_read_t's priority for a read that says none: 0, so a program that sets no priority has its reads in the
/// order it starts them. Any other value of an int8_t is a priority as well.
#define CD_READ_PRIORITY_NORMAL			0
/// @brief cd_read_t's priority: a read that goes before the others.
#define CD_READ_PRIORITY_HIGH			1

/// @brief The call did what it was asked.
#define CD_READ_OK			0
/// @brief A read with no buffer or no length or a buffer in the VDP1's frame buffer, a configuration out of its range, or
/// a read already queued.
#define CD_READ_ERROR_ARGUMENT		(-1)
/// @brief A sound plays from the disc (codec/stream.h): the drive is the stream's.
#define CD_READ_ERROR_STREAM		(-2)
/// @brief The CD block isn't initialized (cd_block_init()), or the FRT doesn't count the CPU's clock.
#define CD_READ_ERROR_STATE		(-3)
/// @brief The range has a sector at the disc's lead-out or past it (#1179): the file's fad with offset and length asks
/// for what the disc hasn't.
#define CD_READ_ERROR_RANGE		(-4)

/// @brief A read's error when a sector's data never came after Get Then Delete Sector Data (DRDY), or the CD block
/// didn't answer a command (CMOK) in 200 ms: the value cd-block_init.c's reads give for the same wait.
#define CD_READ_STATUS_TIMEOUT		0xAA

/// @brief Where a read is. Once it has ended (DONE, CANCELLED or FAILED) it stays so, and may be started again.
typedef enum cd_read_state {
	/// Never started.
	CD_READ_STATE_IDLE,
	/// Waiting for the reads before it.
	CD_READ_STATE_QUEUED,
	/// Its sectors are being taken, or some were and it is set aside for reads of a higher priority.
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
/// bytes, state and error are Janus's, for the program to read; what follows them is Janus's own.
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
	/// The higher goes first (CD_READ_PRIORITY_*); reads of one priority go as they were started.
	int8_t priority;
	/// Started while a read of a lower priority is under way, it has the drive once the sector being taken is in, and
	/// not at the end of that read's range: for one the program needs now. The other's sectors that had come and
	/// weren't taken are read again.
	bool cut;

	/// The bytes in the buffer so far, from its start.
	volatile uint32_t bytes;
	/// Where the read is.
	volatile cd_read_state_t state;
	/// The CD block's status when a command failed (as cd_block_cmd_* return it) or CD_READ_STATUS_TIMEOUT, else 0.
	volatile int32_t error;

	/// Janus's own: the next read queued. The three after it are Janus's too: they time the wait for the drive that
	/// cd_read_stats_t's figures tell.
	cd_read_t *next;
	uint32_t wait_at; ///< When it began to wait for the drive.
	bool held; ///< It waits for a read of a lower priority, under way.
	bool passed; ///< It waits for a read that went before it.
};

/// @brief How the reads go. cd_read_config_set() before the first read, or with none queued.
typedef struct cd_read_config {
	/// Sectors taken between two calls of cd_read_update() at most, 1 to CD_READ_SECTORS_PER_UPDATE_MAX: a cap on
	/// the window, which is what keeps the frame.
	uint8_t sectors_per_update;
	/// The CPU's interrupt mask during a tick's steps and the CPU's copy, 0 to 15 (15: nothing is taken meanwhile, nor
	/// the V blank): the interrupts above it are taken then.
	uint8_t copy_level;
	/// Who copies a sector: CD_READ_COPY_DMA (0) or CD_READ_COPY_CPU.
	uint8_t copy;
} cd_read_config_t;

/// @brief The configuration a program has with no cd_read_config_set().
#define CD_READ_CONFIG_DEFAULT { \
	.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_DEFAULT, .copy_level = CD_READ_COPY_LEVEL, \
	.copy = CD_READ_COPY_DMA \
}

/// @brief The reads' figures since the program started: copies of the counts, 96 bytes.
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
	/// tick, and what the DMAC's words make the program wait for the bus. In it: the interrupts above copy_level
	/// taken during a tick.
	uint32_t frt;
	/// Windows opened.
	uint32_t windows;
	/// A sector's take as the windows count it now, in the FRT's counts (0 before the first): from its command to its
	/// copy's end, the longest of the last ones. With the DMAC's copy the program runs during most of it. Sound RAM's
	/// sectors and the VDPs' memories' are counted apart from the other memories': this is the last sector's kind.
	uint32_t cost;
	/// Times the timer's compare was found passed once written (FRC had reached it while it was set) and was set
	/// again further on: one written late would come a turn of FRC later, 19.5 ms at phi/8 in 320 mode.
	uint32_t late;
	/// Sectors the DMAC copied: with cpu's, sectors.
	uint32_t dma;
	uint32_t cpu; ///< Sectors the CPU copied.
	/// A sector's transfer by the DMAC, in the FRT's counts, from its start to the tick that found it ended (0 before the
	/// first): the longest of the last ones, as cost. On the native it is that tick's own time: it makes the whole
	/// transfer as it starts.
	uint32_t transfer;
	/// What a sector costs the master, in the FRT's counts: the ticks' time from its command to its transfer's end told
	/// to the CD block (0 before the first), the longest of the last ones. frt over sectors is the mean, with the ticks
	/// that wait for the drive in it.
	uint32_t master;
	/// Sectors taken with no window, by reads that had had none for CD_READ_STARVED_US: of sectors, and 0 in a program
	/// whose frames have an idle as long as cost.
	uint32_t starved;
	/// Reads that went before another of a lower priority, queued or under way, when they were started.
	uint32_t before;
	/// Times a read under way was set aside for one of a higher priority.
	uint32_t aside;
	/// The longest a read waited for one of a lower priority under way to give the drive up, from its start to the
	/// drive's being its own, in the FRT's counts (32 bits of them, 21 minutes at phi/8). A read made with
	/// cd_block_sectors_read() meanwhile isn't in it whole.
	uint32_t held;
	/// The longest a read that others went before waited for the drive, from its start or from when it was set aside,
	/// counted as held.
	uint32_t behind;
	/// The V-blank-ins that found a sector's take under way: with the DMAC's copy 0, or a few where a take was longer than cost
	/// said.
	uint32_t blank;
} cd_read_stats_t;

/// @brief Sets how the reads go, for the reads started from then on.
///
/// @returns CD_READ_OK, or CD_READ_ERROR_ARGUMENT for a value out of its range or with a read queued.
///
/// @param config The sectors a window takes at most, who copies them, and the mask while the CPU does.
///
/// ### Example
/// @code{.c}
/// // A game at 30 frames a second: a 2x drive's sectors are 5 a frame
/// cd_read_config_t config = CD_READ_CONFIG_DEFAULT;
/// config.sectors_per_update = 6;
/// (void)cd_read_config_set(&config);
/// @endcode
int32_t cd_read_config_set(const cd_read_config_t *config);

/// @brief Queues the read by its priority and returns: its state is CD_READ_STATE_QUEUED or _READING, and bytes 0.
///
/// @returns CD_READ_OK, CD_READ_ERROR_ARGUMENT, CD_READ_ERROR_STREAM, CD_READ_ERROR_STATE or CD_READ_ERROR_RANGE.
/// Refused, the read is left as it was.
///
/// @details With no read queued, and the disc perhaps another than the one cd_block_init() found, it reads the TOC first
/// and waits for it.
///
/// @param read The read: its fad, offset, length, buffer, done, work, priority and cut set, the rest Janus's. It stays
/// the program's to keep, untouched, until it has ended and the next cd_read_update() has told it: until then it is in
/// Janus's lists by its next, a cancelled one too. cd_read_wait() and cd_read_release() take it out of them at once. One
/// started again before that has its own members set one by one.
///
/// ### Example
/// @code{.c}
/// extern uint8_t buffer[1400 * 2352], store[64 * 2352]; // the program's own, each file's length in whole sectors
/// extern void level_ready(cd_read_t *read, void *work); // the program's own, called when it ends
/// static cd_read_t level, samples, picture;
/// extern cdfs_path_entry_t entry, sounds, sky;	// cdfs_path_find("COURSE1.BIN", &entry) while the game loaded
/// level = (cd_read_t){ .fad = entry.starting_fad, .length = entry.size, .buffer = buffer, .done = level_ready };
/// if (cd_read_start(&level) != CD_READ_OK) {
/// 	// CD_READ_ERROR_STREAM: a sound plays from the disc
/// }
/// // Samples that can wait, straight into sound RAM; and a picture this frame lacks, which goes before them at once
/// samples = (cd_read_t){ .fad = sounds.starting_fad, .length = sounds.size, .buffer = (void *)0x25A40000,
/// 	.priority = CD_READ_PRIORITY_LOW };
/// (void)cd_read_start(&samples);
/// picture = (cd_read_t){ .fad = sky.starting_fad, .length = sky.size, .buffer = store, .cut = true };
/// (void)cd_read_start(&picture);
/// @endcode
int32_t cd_read_start(cd_read_t *read);

/// @brief Takes the read back. A queued one never reads; the one being read stops at the sector it is taking, and the
/// drive stops. Its state is CD_READ_STATE_CANCELLED at once, and cd_read_update() tells its end. Its buffer is the
/// program's once this returns: a sector's transfer under way goes elsewhere. A read that isn't queued (ended, or never
/// started) is left as it is.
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

/// @brief Waits for a read to end, tells it (its done called, if no cd_read_update() has), and gives its struct back: it
/// is the program's again once this returns, so it may be on the stack.
///
/// @details The other reads go on meanwhile, and those before it in the queue are read first; the ones that end are told
/// by the next cd_read_update(). The sectors are taken as they come, whatever the window and sectors_per_update say, for
/// the program has no frame to keep while it waits here. The master's, outside every interrupt handler, with the
/// interrupts on: the reads go by the timer's. If its done starts it again, that one is waited for as well.
///
/// @returns How it ended: CD_READ_STATE_DONE, _CANCELLED or _FAILED (error says why). CD_READ_STATE_IDLE for one never
/// started, and at once the state of one ended already.
///
/// @param read The read, started.
/// @param fields The fields to wait at most, about 60 or 50 a second: a read that hasn't ended by then is cancelled
/// (cd_read_cancel()). 0, as long as it takes.
///
/// ### Example
/// @code{.c}
/// // A file's part this program can't go on without, read behind whatever is queued
/// static bool part_read(fad_t fad, void *to, uint32_t bytes)
/// {
/// 	cd_read_t read = { .fad = fad, .length = bytes, .buffer = to, .priority = CD_READ_PRIORITY_HIGH, .cut = true };
///
/// 	if (cd_read_start(&read) != CD_READ_OK) {
/// 		return false;
/// 	}
/// 	return cd_read_wait(&read, 0) == CD_READ_STATE_DONE;	// read is this function's again
/// }
/// @endcode
cd_read_state_t cd_read_wait(cd_read_t *read, uint32_t fields);

/// @brief Takes a read back, if it hasn't ended, and gives its struct back at once: for one that goes away before the
/// next cd_read_update(). It is told to nobody: its done isn't called.
///
/// @param read The read, in any state. One never started is left as it is, and its struct must then have been set to 0
/// or by an initializer, as cd_read_start()'s.
///
/// ### Example
/// @code{.c}
/// extern cd_read_t *course; // the program's own, from malloc
/// // The race is left: the course's read and its struct with it
/// cd_read_release(course);
/// free(course);
/// @endcode
void cd_read_release(cd_read_t *read);

/* libcodec's own (#1224): the priorities of a shared sound's reads and of the blocking reads made while one plays; and
 * what is called, over and over, while the program waits for a read, or NULL. While one is set the blocking reads go by
 * the queue. */
#define __CD_READ_PRIORITY_STREAM		INT8_MAX
#define __CD_READ_PRIORITY_BLOCKING		(INT8_MAX - 1)
void __cd_read_keeper_set(void (*keeper)(void));

/// @brief Once each frame, at its start (the top of the game's loop): the window closes, the frame's length is
/// measured, and each read that has ended since the last call is told, its done called in the order they ended. It
/// takes no sector itself: the timer's ticks do, in the window cd_read_idle() opens. Call it right after the wait that
/// ends the frame, not after its work: the window's end is counted from here.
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
/// vdp1_sync(), before vdp1_sync_wait()): the window opens, and the reads take sectors until the V blank that ends the
/// wait, each only if its measured cost ends before then; past it, if the program still waits, until the next. For a
/// program that doesn't wait for the V blank it is the next frame's start as the last frames foretell it. Without this
/// call the window opens at cd_read_update() and is the whole frame: the reads go beside the frame's work, for a game
/// whose idle is shorter than a sector's take.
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
/// const uint32_t sector = stats.master * 1000 / cpu_frt_count_1ms_get();	// and the last sectors, each
/// @endcode
void cd_read_stats_get(cd_read_stats_t *stats);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_READ_H_ */
