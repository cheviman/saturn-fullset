/**
 *    Name:         pc_link.h
 *    Description:  A server for a PC on the other end of the master's SCI (#1076): it takes a block of memory, gives one
 *                  and runs a program, with antime's USB cartridge's commands as libssusb speaks them, and takes the
 *                  program's own assets converted again (#28)
 *    Version:      0.4.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.4.0: by interrupt no faster than N + 1 = 3, #1215; 0.3.0: reception by the DMAC, #1081), 28-12-2026 (0.2.0: the program held while a PC reads its picture, #1090), 28-12-2026 (0.2.1:
 *                  PC_LINK_STAGING_RUN_SIZE is 256, with the run shared with program_exec(), #1138)
 *    Author:       Sebastian Toyos
 *
 *    pc_link_open() takes the SCI, and pc_link_poll() goes in the program's loop, between frames. docs/pc-link.md is
 *    the protocol: the commands, what each answers and how the line gets back in step.
 *
 *    The SCI is one line, and what the PC reads after a command is the command's answer: a character of a log in the
 *    middle would be taken for it. So while the server is open the master's log lines (sys/log.h) and stdout's text wait
 *    in memory, and the PC asks for them (#1080): `janus reload` does, and prints them. A line that finds no room is
 *    lost, and the log says how many were. What the PC never asked for goes out as text when the server is closed, and so
 *    does a crash's text, at the server's rate, after the log's last kilobyte: nothing else runs after a crash. The
 *    slave's lines are on its own SCI, as with no server.
 *
 *    What it writes. The PC says the addresses and the sizes, so each is checked before a byte is written. A block
 *    goes to work RAM, to either VDP's VRAM or to sound memory, never over the running program, its heap, its stacks or
 *    the staging buffer (pc_link_config_t's areas opens parts of the program's own memory). A color RAM address is
 *    refused: it takes no byte writes (ST-058-R2, 1.3), and the bytes are written as they come.
 *
 *    What it can't do. A program sent to run takes the place of the one that runs the server, and the server with it.
 *    What lands on the running program waits in the staging buffer until all of it has come and its check is right, so
 *    one that comes damaged leaves the running program as it was. Then the slave, the DMAs, the interrupts, the sound
 *    CPU and both VDPs' drawing are stopped, a few instructions outside both programs copy it over, and it starts with
 *    the caches empty. The PC talks to the new program only if that one opens the server too. Nothing stops the PC
 *    from writing over what the slave or a DMA is reading; the program knows when its server is polled.
 *
 *    //? Which SH-2's SCI reaches the console's rear connector isn't measured (#1, #92): the server is the master's, as
 *    the log is.
 */

#ifndef _JANUS_PC_LINK_H_
#define _JANUS_PC_LINK_H_

/// @file
/// @brief A server for a PC on the master's serial line: upload, download, run, and a program's assets sent again
/// while it runs.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

__BEGIN_DECLS

/// @defgroup PC_LINK PC link

/// @addtogroup PC_LINK
/// @{

/// @brief The rate pc_link_open() takes with none given: the log's, and what libssusb's serial driver opens at.
#define PC_LINK_RATE_DEFAULT	9600UL

/// @brief The interrupt level the server's interrupts have with none given: above every other of Janus's, so that a
/// handler of another source is what a byte waits for, and never a lower level.
#define PC_LINK_PRIORITY_DEFAULT	15

/// @brief The bytes of the staging buffer the run of a program takes for itself, at its end.
#define PC_LINK_STAGING_RUN_SIZE	256

/// @brief The most assets a program registers.
#define PC_LINK_ASSETS_MAX	256

/// @brief The channel of the master's DMAC that receives by @ref PC_LINK_RECEIVE_DMA.
///
/// @details Channel 0 is what Janus's own transfers and clears take, libmic3d's and libsgl's too, and each of them waits
/// for the channel to end first, which a reception never does. Channel 1 is cd_read's copy (cd-block/read.h), which the
/// CPU makes while the server has it. The slave's DMAC is another one, and its SCI another one too.
#define PC_LINK_DMAC_CHANNEL	1

/// @brief The least bytes of pc_link_config_t's ring.
#define PC_LINK_RING_SIZE_MIN	64
/// @brief The most bytes of pc_link_config_t's ring.
#define PC_LINK_RING_SIZE_MAX	0x00100000UL

/// @brief A part of memory.
typedef struct pc_link_area {
	/// Its start.
	void *address;
	/// Its bytes; 0 for none.
	uint32_t size;
} pc_link_area_t;

/// @brief How the server receives.
typedef enum pc_link_receive {
	/// By the SCI's receive interrupt: the program's loop polls when it can, once a frame or less. The SCI holds one
	/// character while the next comes, so nothing may keep the interrupts masked for longer than a character. Janus's own
	/// V-blank-in handler runs at the SCI's highest level for up to 130 us, so pc_link_open() takes no rate faster than
	/// 69,985 bit/s at 320 dots (74,574 at 352): 104,977 and above are by @ref PC_LINK_RECEIVE_POLL or
	/// @ref PC_LINK_RECEIVE_DMA. A program whose own handlers, with what the DMA queue sends in the V blank, take longer
	/// than a character still loses, and then asks for a lower rate.
	PC_LINK_RECEIVE_INTERRUPT = 0,
	/// In pc_link_poll() alone, for a program that does nothing but poll: once a command starts it stays there until the
	/// command ends, with every interrupt masked, so it keeps up at the highest rate. No V-blank is handled meanwhile and
	/// cpu_perf and CLOCK_MONOTONIC lose that time. A poll that comes later than a character after a command starts
	/// loses the command.
	PC_LINK_RECEIVE_POLL      = 1,
	/// By the SCI's receive request to the master's DMAC, channel @ref PC_LINK_DMAC_CHANNEL, into pc_link_config_t's
	/// ring, and no interrupt of the SCI at all: what a program masks delays nothing, so it keeps up at the highest rate
	/// with a program that draws. pc_link_poll() takes the ring's bytes, and also sends each answer whole before it
	/// returns: an upload holds the program for as long as it takes on the line. The priority isn't used.
	///
	/// The channel is the server's while it is open. A program that transfers on it, cpu_dmac_memset() with 1,
	/// cd_block_transfer_data_dmac() with it, waits for good; one that sets it closes the server at the next
	/// pc_link_poll(), with a log_error(). Open it with no cd_read queued: a sector's copy that has just ended isn't
	/// told apart from a free channel.
	PC_LINK_RECEIVE_DMA       = 2
} pc_link_receive_t;

/// @brief How the server is opened. Every field's 0 is its default.
typedef struct pc_link_config {
	/// Bits per second, 0 for @ref PC_LINK_RATE_DEFAULT. pc_link_rate_get() lists the ones the SCI makes exactly; one
	/// more than 2.8% away from what it can make is refused, as 57600 and 115200 are.
	uint32_t rate;
	/// How it receives.
	pc_link_receive_t receive;
	/// The level of its interrupts, 1 to 15; 0 for @ref PC_LINK_PRIORITY_DEFAULT.
	uint8_t priority;
	/// Where a program that lands on this one, and an asset, wait until they are whole; none if its size is 0. 4 bytes
	/// aligned, in work RAM, and nothing else's while the server is open. A program to run needs as many bytes as it has
	/// in high work RAM, and @ref PC_LINK_STAGING_RUN_SIZE more; an asset, its converted size.
	pc_link_area_t staging;
	/// Parts of the running program's own memory the PC may write too; NULL for none. The array stays the program's
	/// while the server is open.
	const pc_link_area_t *areas;
	/// How many.
	uint32_t areas_count;
	/// Where the log's lines and stdout's text wait for the PC to ask: work RAM, nothing else's while the server is open.
	/// Its bytes rounded down to a power of two are used. None, or fewer than 1024: 1024 of Janus's own, 1 second of a line
	/// a frame of 17 characters. While an asset goes by none is asked for: 64 KB take 12.5 seconds at 52488 bit/s.
	pc_link_area_t log;
	/// Called by pc_link_poll() before this program is replaced by the one the PC sent, for what only the program knows
	/// how to stop; NULL for nothing. What Janus started it stops itself.
	void (*replaced)(uint32_t address);
	/// By @ref PC_LINK_RECEIVE_DMA, where the DMAC puts what comes: work RAM, nothing else's while the server is open,
	/// @ref PC_LINK_RING_SIZE_MIN to @ref PC_LINK_RING_SIZE_MAX bytes. It goes back to its start when pc_link_poll()
	/// has taken everything past its half, so it wants twice what comes between two polls: at 209,953 bit/s a frame is
	/// 350 bytes, and 4 KB take 195 ms. One that fills stops the channel and loses nothing until a second character
	/// waits, which is counted as an overrun. It is read past the cache.
	pc_link_area_t ring;
} pc_link_config_t;

/// @brief What pc_link_open() says.
typedef enum pc_link_result {
	/// The server is open.
	PC_LINK_OK            = 0,
	/// The SCI can't make that rate well enough for the PC to read it, or it is by interrupt and faster than
	/// @ref PC_LINK_RECEIVE_INTERRUPT takes.
	PC_LINK_ERROR_RATE    = 1,
	/// The staging buffer isn't 4 bytes aligned, isn't whole in work RAM, or is too small to be of use.
	PC_LINK_ERROR_STAGING = 2,
	/// Called on the slave.
	PC_LINK_ERROR_CPU     = 3,
	/// The log's buffer isn't whole in work RAM.
	PC_LINK_ERROR_LOG     = 4,
	/// pc_link_gdb_start() with no server open.
	PC_LINK_ERROR_CLOSED  = 5,
	/// What pc_link_gdb_start() was given isn't the stub, or is one before its 1.1.0.
	PC_LINK_ERROR_STUB    = 6,
	/// The last 8 KB of low work RAM, where the stub goes, are something else's.
	PC_LINK_ERROR_MEMORY  = 7,
	/// @ref PC_LINK_DMAC_CHANNEL has a transfer under way, or one waiting for its request.
	PC_LINK_ERROR_DMAC    = 8,
	/// By DMA with no ring, one of a size out of its range or not whole in work RAM.
	PC_LINK_ERROR_RING    = 9
} pc_link_result_t;

/// @brief What has happened on the line since pc_link_open().
typedef struct pc_link_counts {
	/// Commands done.
	uint32_t done;
	/// Commands refused, unknown ones included.
	uint32_t refused;
	/// Commands lost on the way: cut short, or with a check that wasn't right.
	uint32_t damaged;
	/// Characters lost because the one before hadn't been read (ORER).
	uint32_t overruns;
	/// Characters with their stop bit at 0 (FER): another rate, a break or noise.
	uint32_t framings;
} pc_link_counts_t;

/// @brief An asset the PC may send again while the program runs. saturn_add_asset's RELOAD makes one for each asset,
/// `<name>_reload`, in the asset's header.
///
/// @details An asset read from the disc (saturn_asset_file) has none made: the program fills one, with one part, the
/// buffer it read the file into, its header's `<NAME>_FILE_SIZE` and `<NAME>_LAYOUT`.
typedef struct pc_link_asset {
	/// The asset's name, 47 bytes at most.
	const char *name;
	/// What the program was compiled with of the asset: a check of its header's text (its sizes, its counts, where each
	/// part is). A conversion with another one is refused.
	uint32_t layout;
	/// The bytes of the converted asset, all its parts.
	uint32_t size;
	/// Where each part goes: they come one after another, each on 4 bytes.
	const pc_link_area_t *parts;
	/// How many.
	uint32_t parts_count;
} pc_link_asset_t;

/// @brief Open the server: it takes the master's SCI until pc_link_close().
///
/// @details After the resolution is set: the rate comes from the CPU's clock, which the 320 and the 352 modes change. A
/// program that goes from one to the other closes the server first and opens it again after: a character's interrupt
/// while the boot ROM changes the clock may leave the CPU in the ROM. The boot ROM uses the SCI in bup_init() too, so
/// that goes before.
/// It takes the FRT's overflow interrupt for cpu_perf (cpu/perf.h) when nothing has it, to know how long the line has
/// been quiet.
///
/// @param config How; NULL for every default: no staging, so nothing that needs it.
/// @return @ref PC_LINK_OK, or why it isn't open.
///
/// ### Example
/// @code{.c}
/// const pc_link_config_t config = {
/// 	.rate = 52488, // at 320 dots, NTSC
/// 	.staging = { (void *)LWRAM(0x00080000), 0x00080000 }
/// };
/// if (pc_link_open(&config) != PC_LINK_OK) {
/// 	log_warn("no PC link");
/// }
/// @endcode
extern pc_link_result_t pc_link_open(const pc_link_config_t *config);

/// @brief Close it: the SCI goes back to the log and stdout, at their rate.
///
/// ### Example
/// @code{.c}
/// pc_link_close();
/// log_info("the log's again");
/// @endcode
extern void pc_link_close(void);

/// @brief The server's turn, in the program's loop, between frames: it finishes the commands that have come, puts an
/// asset's new data in its place, and runs a program the PC sent, in which case it doesn't return.
///
/// @details An asset is put in its place only here, and only when no DMA is running and none is queued for the next
/// V-blank: with one, it waits for the next call. With no server open it does nothing.
///
/// While a PC reads the screen's picture (docs/pc-link.md, 45H) it doesn't return, so that VRAM, color RAM and the VDP2's
/// registers stay as the last frame left them: it goes on when the PC says so, or after 5 seconds of nothing from it.
///
/// ### Example
/// @code{.c}
/// while (true) {
/// 	pc_link_poll();
/// 	// draw the frame
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
extern void pc_link_poll(void);

/// @brief The rate the SCI really has, in bits per second, which is what the PC should open its port at.
///
/// @details It divides the CPU's clock by a whole number: at 26.8741 MHz (NTSC, 320 dots) by 209,954, 104,977, 69,985,
/// 52,489..., at 28.6364 MHz (352) by 223,722, 111,861, 74,574, 55,930... A USB adapter takes any of them. By interrupt
/// the third is the highest taken, and the fourth leaves more room for a program's own V-blank handlers;
/// docs/pc-link.md has what was measured.
/// @return Bits per second, 0 with no server open.
///
/// ### Example
/// @code{.c}
/// dbgio_printf("PC link at %lu bit/s\n", pc_link_rate_get());
/// @endcode
extern uint32_t pc_link_rate_get(void);

/// @brief What has happened on the line since it was opened.
/// @param[out] counts The counts.
///
/// ### Example
/// @code{.c}
/// pc_link_counts_t counts;
/// pc_link_counts_get(&counts);
/// dbgio_printf("%lu done, %lu lost\n", counts.done, counts.damaged);
/// @endcode
extern void pc_link_counts_get(pc_link_counts_t *counts);

/// @brief The assets the PC may send again. Any other is refused.
/// @param assets The program's list, which stays its own; NULL for none.
/// @param count  How many.
/// @return false when they are more than @ref PC_LINK_ASSETS_MAX, and then the list is the one before.
///
/// ### Example
/// @code{.c}
/// // logo_reload is in logo.h, from saturn_add_asset(... logo.png ... RELOAD); this one by hand
/// static uint8_t file[1024];
/// static const pc_link_area_t part = { file, sizeof(file) };
/// static const pc_link_asset_t map = { "map", 0x12345678, sizeof(file), &part, 1 };
/// static const pc_link_asset_t * const assets[] = { &map };
/// pc_link_assets_set(assets, 1);
/// @endcode
extern bool pc_link_assets_set(const pc_link_asset_t * const *assets, uint32_t count);

/// @brief Whether pc_link_poll() has put new data in an asset's place since the last time this was asked of it: true
/// once for each change. The program then uploads it again as it did at its start.
/// @param asset One of pc_link_assets_set()'s list.
/// @return true when it changed.
///
/// ### Example
/// @code{.c}
/// static uint8_t file[1024];
/// static const pc_link_area_t part = { file, sizeof(file) };
/// static const pc_link_asset_t map = { "map", 0x12345678, sizeof(file), &part, 1 };
/// pc_link_poll();
/// if (pc_link_asset_changed(&map)) {
/// 	vdp_dma_enqueue((void *)VDP2_VRAM_ADDR(0, 0), file, sizeof(file));
/// }
/// @endcode
extern bool pc_link_asset_changed(const pc_link_asset_t *asset);

/// @brief Let gdb stop the program over the server's line, which both share: breakpoints, steps, registers and memory.
///
/// @details The stub is not in Janus: it is libyaul-gdbstub's `gdbstub.bin` (docs/pc-link.md, section 8), which the program
/// brings, in its binary or from its disc. It is copied to the last 8 KB of low work RAM, which nothing else may have: a
/// stack, the server's buffers, or lwram_malloc()'s heap, which leaves them free when its first call comes after this one.
///
/// It takes the master's exceptions, which stop the program for gdb instead of showing Janus's screen, and TRAPA 32. The
/// slave isn't stopped, nor are the sound CPU, the VDPs and the DMAs. While the program is stopped its interrupts are too,
/// and the server answers the PC as ever.
///
/// pc_link_close() ends it, and so does pc_link_open(), which closes first.
///
/// gdb's breakpoints don't outlive it: they are taken out, where the program's code is still under them, at pc_link_close(),
/// at gdb's detach and its kill (after which the program goes on), and when another gdb connects. A cable that comes off
/// or a gdb that dies isn't seen, as the line has no carrier: the program stops at the next one and waits for a gdb.
///
/// @param stub The stub's binary.
/// @param size Its bytes.
/// @return @ref PC_LINK_OK, also when it had started already, or why it hasn't.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t asset_gdbstub[]; // gdbstub.bin, by saturn_add_builtin_asset()
/// extern const uint8_t asset_gdbstub_end[];
/// (void)pc_link_open(NULL);
/// if (pc_link_gdb_start(asset_gdbstub, asset_gdbstub_end - asset_gdbstub) != PC_LINK_OK) {
/// 	log_warn("no gdb");
/// }
/// // then, on the PC: sh2eb-elf-gdb game.elf, set serial baud 9597, target remote COM3
/// @endcode
extern pc_link_result_t pc_link_gdb_start(const void *stub, uint32_t size);

/// @brief Stop here and wait for gdb, once pc_link_gdb_start() has said @ref PC_LINK_OK; nothing before that.
///
/// ### Example
/// @code{.c}
/// pc_link_gdb_break();
/// @endcode
extern void pc_link_gdb_break(void);

/// @}

__END_DECLS

#endif /* !_JANUS_PC_LINK_H_ */
