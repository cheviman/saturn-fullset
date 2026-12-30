/**
 *    Name:         cd-block_read.c
 *    Description:  Files read from the CD in the background while the game runs (#682): see cd-block/read.h. A queue of
 *                  reads, and the commands that take their sectors, sent from a tick of the FRT's compare B.
 *    Version:      0.9.0
 *    Created:      10-12-2026
 *    Modified:     29-12-2026 (0.9.0: a stream may read its sound as these reads (__cd_read_keeper_set()): the
 *                  blocking reads are then reads of the queue too, and the stream goes on while one is waited for, #1224);
 *                  29-12-2026 (0.8.1: a sector waiting for a V blank to go by starves too, #1207);
 *                  29-12-2026 (0.8.0: a range past the disc's lead-out refused, CD_READ_ERROR_RANGE; the lead-out is read
 *                  by cd_block_init(), so no first read of a frame waits for it, #1179);
 *                  28-12-2026 (0.7.1: stats.blank counts no sector whose command hasn't gone out, #982);
 *                  28-12-2026 (0.7.0: the VDP2's and the VDP1's memory as a read's buffer: colour RAM written in words,
 *                  the VDP memories' takes counted apart, the frame buffer refused, #1120);
 *                  25-12-2026 (0.6.3: a compare's least time by the FRT's divisor, #1055);
 *                  24-12-2026 (0.6.2: cd_read_start() lets go what a blocking read had read ahead, #1023);
 *                  24-12-2026 (0.6.1: a whole tick runs at copy_level, and one that stopped another handler is put off,
 *                  #996);
 *                  24-12-2026 (0.6.0: cd_read_wait() and cd_read_release(), and a read taken back is let go at once,
 *                  #994);
 *                  23-12-2026 (0.5.3: no sector's take is under way at a VBLANK-IN, stats.blank, #982);
 *                  23-12-2026 (0.5.2: a tick's steps leave the V-blank-in interrupt in, so its handler is in time for
 *                  the frame buffer's change, #982);
 *                  23-12-2026 (0.5.1: a refused Reset Selector or connection goes again after a Get Status, #991);
 *                  21-12-2026 (0.5.0: the queue goes by priority, and a read under way is set aside for one of a
 *                  higher priority; sound RAM written in words, with a take's cost of its own, #943);
 *                  21-12-2026 (0.4.0: the idle's window ends at the V blank the program waits for, whatever the last
 *                  frames' lengths, and goes on to the next if it still waits; a read with nothing for
 *                  CD_READ_STARVED_US has a sector with no window, #940);
 *                  21-12-2026 (0.3.0: a sector's words are moved by the SH-2's DMAC, started by a step and ended by a
 *                  later one, #925);
 *                  21-12-2026 (0.2.0: a compare found passed once written is set again, stats.late, #715);
 *                  20-12-2026 (0.2.0: a sector is begun only in the window, the frame's idle, and only if its measured
 *                  cost ends before the next frame, #715);
 *                  10-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The engine sends one command at a time and never waits for it: a step sends it and returns, and a later step
 *    reads its answer once CMOK says there is one. Between those two the game runs. The commands and their registers
 *    are those cd-block_cmds.c sends through cd_block_cmd_execute(), which waits for the answer with every interrupt
 *    masked; the difference here is only who waits.
 *
 *    A sector's 2,048 bytes are moved by the SH-2's own DMAC (#925), started by the step that finds them at the data
 *    port and ended by a later one: _copy_begin() and _copy_look(). Where it can't take them, the CPU copies them in
 *    the step.
 *
 *    Each phase is a command to send (or a flag to wait for) and what its answer means. A step with no command out runs
 *    the phase's action, which sends the same command however many times it's run: a refused command is sent again by
 *    running the action again. What changes the counts is done in the answers and the moves between phases.
 *
 *    A read's sectors make a sequence from its first (the one with offset's byte) to its last. requested, taken and
 *    buffered count them: asked of the drive, copied to the buffer, and in the partition at the last look. Only this
 *    code takes sectors out of the partition and no more come than were asked for, so the partition's count says which
 *    sector comes next (codec/stream.c reads its file the same way).
 *
 *    A read set aside for one of a higher priority (#943) goes back to the queue with its bytes: they say which sector
 *    of its sequence comes next when its turn comes again. The partition is emptied between two reads, so nothing of
 *    it stays there.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <cd-block.h>
#include <cd-block/read.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>

#include <scsp/sound.h>

#include <cpu-internal.h>
#include <vdp-internal.h>
#include <watch.h>

#include "cd-block-internal.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_WORDS		(SECTOR_SIZE / 2)

// The B-bus memories a buffer may be in beside sound RAM, their physical addresses: the VDP1's from its VRAM, its frame
// buffer at 0x80000 and its registers at 0x100000 (ST-013-R3, the address map); the VDP2's VRAM, then colour RAM from
// 0x100000 (ST-058-R2 1.2, Figure 1.2, p. 3).
#define VDP_FIRST		0x05C00000UL
#define VDP_SIZE		0x00400000UL
#define FRAME_BUFFER_FIRST	0x05C80000UL
#define VDP1_REGISTERS_FIRST	0x05D00000UL
#define COLOR_RAM_FIRST		0x05F00000UL
#define COLOR_RAM_SIZE		0x00080000UL
// A take's cost is kept by where the buffer is (_e.memory), for a write there takes its own time.
#define COST_MEMORY		0
#define COST_SOUND		1
#define COST_VDP		2
#define COSTS			3
// Sound RAM's first address, without its partition (SCU User's Manual, Figure 1.5, "Sound Region").
#define SOUND_RAM_FIRST		0x05A00000UL

// The CD block's commands as cd-block_cmds.c writes them: CR1's high byte.
#define CMD_GET_STATUS		0x00
#define CMD_END_TRANSFER	0x06
#define CMD_PLAY		0x10
#define CMD_SEEK		0x11
#define CMD_CONNECT		0x30
#define CMD_RESET_SELECTOR	0x48
#define CMD_SECTOR_NUMBER	0x51
#define CMD_GET_DELETE		0x63

// Play Disc's start and count are a frame address and a sector count when bit 7 of their high byte is set
// (cd_block_cmd_disk_play()).
#define PLAY_FAD		0x80
// Seek Disc to this position holds the pickup where it is: the drive pauses (CD_BLOCK_SEEK_PAUSE, cd-block_cdda.c).
#define SEEK_PAUSE		0xFFFFFFUL

// The FRT's bits this writes (SH7604 Hardware Manual, section 11): TOCR's OCRS selects OCRB at the address OCRA and
// OCRB share. The bit cpu_frt_ocb_set() writes too.
#define TOCR_OCRS		0x10

// The DMAC's bits this reads (the same manual, section 9): CHCR's DE, on while the channel is armed, and TE, set when
// the last word has been written (9.2.4, pp. 240-241); DMAOR's DME, without which no channel runs, and NMIF and AE,
// with either of which every channel halts (9.2.7, pp. 243-244).
#define CHCR_DE			0x00000001UL
#define CHCR_TE			0x00000002UL
#define DMAOR_DME		0x00000001UL
#define DMAOR_NMIF		0x00000002UL
#define DMAOR_AE		0x00000004UL
// The master's other channel: Janus's own copies and clears (cpu/dmac.h's callers) are all on it.
#define DMAC_CHANNEL_OTHER	(1 - CD_READ_DMAC_CHANNEL)

// The times between looks, in microseconds, turned to FRT ticks from cpu_frt_count_1ms_get() when a read starts:
//  - ANSWER_US while a command's answer is awaited. The native answers in 0.05 of a sector at 150 a second, 333 us
//    (CD_CMD_LATENCY, emu/src/system_bus). //? The console's time isn't measured: #392's SAROO run gives 1.06 ms a
//    sector for two commands and a copy. A shorter look costs ticks that find nothing, a longer one the drive's pace.
//  - DRIVE_US while the drive reads and nothing is in the partition: a 2x drive's sector is 6.7 ms.
//  - QUIET_US with nothing come of a range that still has sectors to come: the drive is asked whether it stopped, as
//    codec/stream.c's QUIET_TICKS. A drive that seeks or reads is left alone however long it takes.
//  - ESEL_US for Reset Selector's ESEL (cd_block_cmd_selector_reset() waits for it too), and DATA_US for Get Then
//    Delete Sector Data's DRDY. //? Neither time is in any manual we have; past ESEL_US the read goes on without it,
//    past DATA_US the read fails.
//  - ANSWER_MAX_US for a command's answer: past it the read fails, and the next command waits for CMOK (_send()).
//    //? Not in any manual we have: the native answers in 333 us, and a CD block that doesn't answer in 200 ms is
//    taken for one that won't.
#define ANSWER_US		100
#define ANSWER_MAX_US		200000
#define DRIVE_US		2000
#define QUIET_US		200000
#define ESEL_US			20000
#define DATA_US			50000
//  - COPY_FIRST_US for the look at a transfer of the DMAC's before one has been measured: half of what the CPU's copy
//    took on the console (#715: a take 1,052 us). The later ones are looked at when the last ones were about to end,
//    and one past its half says by its count left (TCR) when to look again (_copy_look()).
//  - COPY_MAX_US for a transfer's end: past it the sector is read again. //? Not a time of the hardware: some 50
//    times the CPU's copy, for a DMAC that only waits for the bus and for the other channel.
#define COPY_FIRST_US		500
#define COPY_MAX_US		50000
//  - FIELD_SLACK_US for how far a frame's length may be from a whole number of fields in a program that waits for the
//    V blank: what comes between the blank and its cd_read_update(), the V blank's handlers and commits, isn't the
//    same every frame. A window that goes on past a V blank waits as long for that update. //? Not a time of the
//    hardware, nor measured in a game: under half of the V blank (2.5 ms with 224 lines), where that work goes.
#define FIELD_SLACK_US		1000
//  - BLANK_GUARD_US on each side of a VBLANK-IN where no sector is begun nor under way (_blank_wait()): what the blank's
//    place may be off by. //? Not measured: the fields of an interlaced picture differ by a line (64 us), and the
//    handler that tells the blank is late by what held it.
//  - BLANK_TAKE_US for a take's length before one has been measured: the console's, 1,181 us through a SAROO (#982).
#define BLANK_GUARD_US		100
#define BLANK_TAKE_US		1200
//  - FIELD_DEFAULT_US for cd_read_wait()'s fields where a field's length isn't known (an exclusive monitor's modes):
//    NTSC's.
#define FIELD_DEFAULT_US	16683
// The least time a compare is set ahead, in ticks at phi/8; at another divisor, the ticks that are never shorter than
// these 128 cycles (_arm_min_ticks(), #1055). //? How long the console takes from FRC's read to OCRB's write
// isn't measured, but it is often 16 counts or more: #715's bg disc found 274 compares late in 145 frames on the
// console (the native 1), each set again by _arm() (stats.late), and read 275 sectors a second, against 90 when
// they were left to tick a turn later. The native reads 82 a second, as the console did, with this at 2.
#define ARM_MIN_TICKS		16
// The steps a tick runs at most before it lets the game run.
#define TICK_STEPS		8
// A tick that stopped a handler of a level above copy_level comes back this long after, and this many times in a row at
// most (_tick()): half a millisecond, for a handler that takes longer isn't one of a line's.
#define HELD_US			20
#define HELD_TRIES		25
// The times a refused command (status REJECT or WAIT) is sent.
#define COMMAND_TRIES		3
// The steps a read through cd_block_sectors_read() runs before it takes the drive, to end a sector being taken: the
// spin cd_block_cmd_execute() allows a command.
#define YIELD_STEPS		0x00240000UL
// The engine's clock is FRC's 16 bits carried into 32 (_clock()), which holds only while FRC is read at least once a
// turn (65536 counts, 19.5 ms at phi/8 and 26.8 MHz): a parked timer ticks this far ahead, half a turn, and no step
// asks for more (DRIVE_US is the longest, and _copy_look() stops at it).
#define CLOCK_TICKS		0x8000
// A take's cost, and a sector's other figures, are the longest of the last ones: each new one that is shorter takes
// this part of it off (_longest()).
#define COST_DECAY		8

// What a step asks for next: another at once, or nothing until cd_read_update() or cd_read_start().
#define STEP_NOW		0
#define STEP_PARK		UINT32_MAX

// The lead-out's longword in the TOC, its last (cd-block.h, CD_BLOCK_TOC_ENTRIES), and a longword's frame address.
#define TOC_LEAD_OUT		(CD_BLOCK_TOC_ENTRIES - 1)
#define TOC_FAD_MASK		0x00FFFFFFUL

typedef enum phase {
	// Nothing sent: the queue is looked at.
	PHASE_IDLE,
	// The partition emptied (Reset Selector), and its ESEL.
	PHASE_RESET,
	PHASE_RESET_ESEL,
	// The drive connected to the partition's filter, then asked for what hasn't come of the range.
	PHASE_CONNECT,
	PHASE_PLAY,
	// The partition's count, and the wait before the next count while the drive reads, in the window.
	PHASE_COUNT,
	PHASE_DRIVE_WAIT,
	// A sector to take that waits for a VBLANK-IN to go by (_blank_wait()).
	PHASE_BLANK,
	// A sector taken (Get Then Delete Sector Data), its DRDY, its words moved by the DMAC (the CPU's copy is made in
	// PHASE_DATA's step), and the transfer ended.
	PHASE_GET,
	PHASE_DATA,
	PHASE_COPY,
	PHASE_END,
	// The drive paused, then asked until it says it stopped; the partition is reset after.
	PHASE_HALT,
	PHASE_HALT_STATUS,
	// The drive asked whether it stopped, after QUIET_US with nothing come.
	PHASE_QUIET_STATUS,
	// No sector fits: the window is closed, its time or its sectors are all taken. Nothing until the next window, or
	// until this one goes on past a V blank (_park()).
	PHASE_SLICE
} phase_t;

static cd_read_config_t _config = CD_READ_CONFIG_DEFAULT;
static cd_read_stats_t _stats;

// Where the disc ends, the lead-out's frame address (#1179), or 0 where it isn't known; and the disc's mark
// (__cd_block_disc_mark_any_get()) it was read under. The program's calls alone.
static uint32_t _lead_out;
static uint32_t _lead_out_mark;

// The queue, its head the next to begin (the one read is _e.read, out of it), and the reads ended and not yet told.
static cd_read_t *_queue = NULL;
static cd_read_t *_ended = NULL;
// What the engine holds in the place of a read taken back until its next command (cd_read_cancel()): the program's
// struct may be gone by then (#994).
static cd_read_t _gone = { .state = CD_READ_STATE_CANCELLED };
// The ended reads cd_read_update() is telling, in order: a done that starts one of them again takes it out, as
// cd_read_start() takes a read out of _ended. Only the program's calls touch it, never a tick.
static cd_read_t *_telling = NULL;
// What goes on while the program waits for a read (__cd_read_keeper_set()), or NULL.
static void (*_keeper)(void) = NULL;

static struct {
	phase_t phase;
	// A command sent and not answered, its tries, and the FRT ticks its answer has been awaited.
	bool sent;
	uint32_t tries;
	// A Reset Selector or a connection was refused: a SAROO leaves in their answer the command before's, so Get Status
	// goes before they are sent again (cd-block_execute.c's _unanswered(), #991); and that Get Status is out.
	bool refresh;
	bool refreshing;
	uint32_t sent_waited;
	uint16_t sent_at;
	// The answer's registers.
	uint16_t answer[4];
	// The read the drive works for, and its sequence: first is the file's sector with offset's byte, count the
	// sequence's sectors, skip the bytes of the first before offset.
	cd_read_t *read;
	uint32_t first;
	uint32_t count;
	uint32_t skip;
	uint32_t requested;
	uint32_t taken;
	uint32_t buffered;
	// What taken was when a read of a higher priority first waited for this one, and where this one's buffer is
	// (COST_*).
	uint32_t behind_from;
	uint8_t memory;
	// The drive was left reading the range and nothing has taken it away.
	bool ours;
	// The partition wasn't as it was left: once reset, the sequence goes on from what was taken.
	bool again;
	// A sector's copy is done and its transfer to end; or it failed, with this status.
	bool copied;
	int32_t failing;
	// Where the sector's words go, the read's buffer or _bounce; and the DMAC was halted in the middle of one, so the
	// next is the CPU's.
	uint16_t *words;
	bool halted;
	// FRT ticks waited in the phase, since a sector last came, and when each was last added to.
	uint32_t waited;
	uint16_t waited_at;
	uint32_t quiet;
	uint16_t quiet_at;
	uint32_t halt_tries;
	// Sectors that may still be taken before the next update.
	uint32_t budget;
	// When the read last had a sector, or a window with none in the partition to take; whether it may have one with no
	// window, for having had neither in CD_READ_STARVED_US; and whether the sector being taken is that one.
	uint32_t fed_at;
	bool starved;
	bool starved_take;
	// The timer's compare B is set, and parked (nothing to do until it comes, or until the program asks: _park()).
	bool ticking;
	bool parked;
	// The mask of what the tick stopped, 0 outside a tick (_level()), and the ticks put off in a row for it (_tick()).
	uint8_t under;
	uint32_t held_tries;
	// The engine's clock in FRT counts (_clock()), and whether it has been carried since the frame's update: the
	// timer ran all along, so FRC was read every turn.
	uint32_t clock;
	uint16_t clock_at;
	bool carried;
	// The frame: when its cd_read_update() came, the last frames' lengths from an update to the next (0: none yet),
	// and whether cd_read_idle() came in it.
	uint32_t frame_at;
	uint32_t periods[CD_READ_PERIODS];
	uint32_t period_next;
	bool idle_called;
	// The program is in cd_read_wait(): it has no frame to keep, and the sectors are taken as they come.
	bool blocked;
	// The window: open until window_end, the next frame's start foretold, and the sectors begun in it. window_field is
	// a field's ticks in the window of a program that waits for the V blank, which goes on field by field, else 0.
	bool window;
	uint32_t window_end;
	uint32_t window_field;
	uint32_t window_sectors;
	// A sector's take, from its Get Then Delete's send to its copy's end: the longest of the last ones (COST_DECAY),
	// 0 before the first, sound RAM's and the VDPs' memories apart from the others' (memory: a write there waits for
	// the SCSP's or the VDP's own accesses); and when the one being taken was sent.
	uint32_t cost[COSTS];
	uint32_t take_at;
	// The ticks' time the sector being taken has had so far, from its Get Then Delete, and the FRC it is counted up to:
	// stats.master once its End Data Transfer is answered.
	uint32_t master_sum;
	uint16_t master_at;
	// The times, in ticks.
	uint32_t answer_ticks;
	uint32_t answer_max_ticks;
	uint32_t drive_ticks;
	uint32_t quiet_ticks;
	uint32_t esel_ticks;
	uint32_t data_ticks;
	uint32_t copy_first_ticks;
	uint32_t copy_max_ticks;
	uint32_t slack_ticks;
	uint32_t starved_ticks;
	uint32_t blank_guard_ticks;
	uint32_t blank_take_ticks;
	uint32_t held_ticks;
	uint32_t arm_min_ticks;
	// The last VBLANK-IN told, in the engine's clock, and whether there was one; a field's ticks, 0 if not known.
	uint32_t blank_at;
	bool blank_known;
	uint32_t field_ticks;
} _e = {
	.phase = PHASE_IDLE,
	.budget = CD_READ_SECTORS_PER_UPDATE_DEFAULT,
	.parked = true
};

// A sector only partly the read's, or one that goes to an odd address, where neither the CPU nor the DMAC can write
// words: its 2,048 bytes come here first.
static uint16_t _bounce[SECTOR_WORDS] __aligned(4);

// FRC at the last VBLANK-IN, and that _clock() hasn't seen it: written by the V-blank-in handler (__cd_read_vblank_in()),
// which may come in the middle of a tick's steps.
static volatile uint16_t _blank_frc;
static volatile bool _blank_told;

void __cd_read_vblank_in(uint16_t frc);
static int _hook(fad_t fad, void *output_buffer, uint32_t length);
static void _tick(void);

// ---------- The CD block ----------

static uint16_t
_hirq(void)
{
	return MEMORY_READ(16, CD_BLOCK(HIRQ));
}

// Sends a command and returns, as cd_block_cmd_execute() does before it waits: CMOK and the flags given cleared
// first (each command's, as cd-block_cmds.c gives them). False, and nothing sent, while the CD block is busy.
static bool
_send(uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4, uint16_t flags)
{
	if ((_hirq() & CMOK) == 0) {
		return false;
	}

	cd_block_hirq_clear(CMOK | flags);
	MEMORY_WRITE(16, CD_BLOCK(CR1), cr1);
	MEMORY_WRITE(16, CD_BLOCK(CR2), cr2);
	MEMORY_WRITE(16, CD_BLOCK(CR3), cr3);
	MEMORY_WRITE(16, CD_BLOCK(CR4), cr4);

	_e.sent = true;
	_e.sent_waited = 0;
	_e.sent_at = cpu_frt_count_get();
	_stats.commands++;
	return true;
}

// ---------- The timer ----------

// The next tick, ticks of the FRT from now: OCRB set that far from FRC. A compare written after FRC has reached it
// matches a turn later (65536 counts, 19.5 ms at phi/8 in 320 mode), so FRC is read again once OCRB holds it: if FRC
// reached it meanwhile, the compare is set again, twice as far, and counted (stats.late). OCRB's low byte is read back
// first: a write to an on-chip module is reported done before it lands, and a read of the same address waits for it
// (SH7604 hardware manual 7.11.2, pp.210-211; #242), so FRC is read once OCRB holds the compare.
static void
_arm(uint32_t ticks)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if (ticks < _e.arm_min_ticks) {
		ticks = _e.arm_min_ticks;
	}

	for (;;) {
		if (ticks > UINT16_MAX - ARM_MIN_TICKS) {
			ticks = UINT16_MAX - ARM_MIN_TICKS;
		}

		const uint16_t from = cpu_frt_count_get();
		uint16_t at = (uint16_t)(from + ticks);

		if (!_e.ticking) {
			// cpu_frt_ocb_set() takes a count of 0 for "off".
			if (at == 0) {
				at = 1;
			}
			// The first: the vector claimed and compare B's interrupt on (cpu/frt.h).
			cpu_frt_ocb_set(at, _tick);
			_e.ticking = true;
		} else {
			regs->tocr |= TOCR_OCRS;
			regs->ocrbh = (uint8_t)(at >> 8);
			regs->ocrbl = (uint8_t)(at & 0xFF);
		}
		(void)regs->ocrbl;

		if ((uint16_t)(cpu_frt_count_get() - from) < ticks) {
			break;
		}
		_stats.late++;
		ticks *= 2;
	}
	_e.parked = false;
}

// The timer off: from the program's side only. The clock is no longer carried, and the window closes: a time taken
// from it now could be a turn short.
static void
_stop(void)
{
	if (_e.ticking) {
		cpu_frt_ocb_clear();
		_e.ticking = false;
	}
	_e.parked = true;
	_e.carried = false;
	_e.window = false;
}

// The engine's clock: FRC's counts since the program's first call, carried past each turn by being read at least
// once a turn (CLOCK_TICKS). A VBLANK-IN told since the last call gets its place in it: taken before FRC is read, so one
// that comes in between is only seen by the next call.
static uint32_t
_clock(void)
{
	const bool told = _blank_told;
	uint16_t blank_frc = 0;

	if (told) {
		_blank_told = false;
		blank_frc = _blank_frc;
	}

	const uint16_t now = cpu_frt_count_get();

	_e.clock += (uint16_t)(now - _e.clock_at);
	_e.clock_at = now;
	if (told) {
		_e.blank_at = _e.clock - (uint16_t)(now - blank_frc);
		_e.blank_known = true;
	}
	return _e.clock;
}

static uint32_t
_us_ticks(uint32_t us, uint32_t ticks_1ms)
{
	const uint32_t ticks = (us * ticks_1ms + 999) / 1000;

	return (ticks == 0) ? 1 : ticks;
}

// A field's ticks, by the TV standard, or 0 where they aren't known (an exclusive monitor's modes, the FRT stopped).
static uint32_t
_field_ticks(void)
{
	const uint32_t field_us = __vdp2_tvmd_field_us();
	const uint32_t ticks_1ms = cpu_frt_count_1ms_get();

	return (field_us == 0 || ticks_1ms == 0) ? 0 : _us_ticks(field_us, ticks_1ms);
}

// ARM_MIN_TICKS at the FRT's divisor: 16, 5 or 2 (phi/8, /32, /128). FRC may be anywhere in its first tick, so past
// phi/8 it takes one more for the time to be whole.
static uint32_t
_arm_min_ticks(void)
{
	const uint8_t div = cpu_frt_clock_div_get();

	return (div == CPU_FRT_CLOCK_DIV_8) ? ARM_MIN_TICKS : (ARM_MIN_TICKS >> (2 * div)) + 1;
}

// ---------- The V blank ----------

// The ticks until a sector may be begun, 0 for now: none is begun that would still be under way at a VBLANK-IN.
//
// The DMAC gives the bus back after each word, but a word of the data port holds it some 24 cycles on the console (922
// us a sector's 1,024), and every bus cycle of the CPU's waits for one. The V-blank-in handler has 1,080 cycles from the
// interrupt to its look at the counters before it writes VBE (VDP1_VBE_DOTS, vdp_sync.c) and takes some 800 of them on
// the native with the bus free: the interrupt's entry alone, the BIOS's and scu_ic_entries.sx's, pushes 15 longwords.
// With a sector on the bus the change waited a field, in 27 of the 81 frames cd_read's bg disc read in (#982, US Model
// 2 with the SAROO). The native moves a whole sector as the transfer is started, so there it costs nothing.
//
// Not a pause of the channel in the handler: it would come after the entry's pushes. And not the CPU's copy in the
// DMAC's place: it takes the program a millisecond. Where the program asks for that copy there is nothing to wait for:
// it lets the interrupt in between two words.
static uint32_t
_blank_wait(void)
{
	const uint32_t field = _e.field_ticks;
	const uint32_t guard = _e.blank_guard_ticks;
	const uint32_t last = (_e.cost[_e.memory] != 0) ? _e.cost[_e.memory] : _e.blank_take_ticks;
	// The longest of the last takes may have been that part longer: cost has come down since (_longest()).
	const uint32_t cost = last + (last / COST_DECAY);
	const uint32_t now = _clock();

	// With no V-blank-in handler of vdp_sync.c's there is no blank to know; and a take as long as a field fits nowhere.
	if (_config.copy != CD_READ_COPY_DMA || !_e.blank_known || field == 0 || cost + (2 * guard) >= field) {
		return 0;
	}

	uint32_t since = now - _e.blank_at;

	if (since >= field) {
		since %= field;
	}

	uint32_t wait = 0;

	if (since < guard) {
		wait = guard - since;
	} else if (field - since < cost + guard) {
		wait = (field - since) + guard;
	}
	return (wait < CLOCK_TICKS) ? wait : CLOCK_TICKS;
}

// The V-blank-in handler's, once the frame buffer's change is asked for (vdp_sync.c): where the blank is.
void
__cd_read_vblank_in(uint16_t frc)
{
	_blank_frc = frc;
	_blank_told = true;

	// In PHASE_GET the bus is still free until the command is sent: a blank that comes while _blank_wait() is asked is one
	// it then waits for (cd_read's bg disc, stopped there: 14 ticks to the blank and the last take 4.8 ms old).
	if ((_e.phase == PHASE_GET && _e.sent) || _e.phase == PHASE_DATA || _e.phase == PHASE_COPY) {
		_stats.blank++;
	}
}

// ---------- The window ----------

// Whether the program waits for the V blank, by its last frames, each from an update to the next: more than half of
// them a whole number of fields long, give or take the slack. Returns a field's ticks, and in first the time from a
// frame's start to the first V blank its wait may end at: a field, and what the earliest of those frames was off its
// own. 0 where the program doesn't wait for it, or the fields' length isn't known (an exclusive monitor's modes).
//
// The fields are counted from the frame's start, not read from the VDP2's V counter: a V counter read takes a latch,
// which drops a Stunner's shot (vdp2/tvmd.h, #36), and the wait of a program with the VDP1's variable mode ends at
// VBLANK-OUT, 2.5 ms after the blank the counter shows, which the frame's own start has in it.
static uint32_t
_wait_field(uint32_t *first)
{
	const uint32_t field = _field_ticks();

	if (field == 0) {
		return 0;
	}

	const uint32_t slack = _e.slack_ticks;
	uint32_t measured = 0;
	uint32_t whole = 0;
	uint32_t earliest = 2 * slack;

	for (uint32_t i = 0; i < CD_READ_PERIODS; i++) {
		const uint32_t period = _e.periods[i];

		if (period == 0) {
			continue;
		}
		measured++;

		const uint32_t over = (period + slack) % field;

		if (period + slack >= field && over <= 2 * slack) {
			whole++;
			if (over < earliest) {
				earliest = over;
			}
		}
	}
	if (whole * 2 <= measured) {
		return 0;
	}
	*first = field + earliest - slack;
	return field;
}

// The window opens until the next frame's start. With a field, the first V blank from now that the program's wait may
// end at (_wait_field()); with 0, this frame's update and the shortest of the last frames. Not before a frame has been
// measured, nor while the clock isn't carried since the update (the time to the end would be a guess).
static void
_window_open(uint32_t field, uint32_t first)
{
	if (!_e.carried) {
		return;
	}

	uint32_t period = 0;

	for (uint32_t i = 0; i < CD_READ_PERIODS; i++) {
		if (_e.periods[i] != 0 && (period == 0 || _e.periods[i] < period)) {
			period = _e.periods[i];
		}
	}
	if (period == 0) {
		return;
	}

	_e.window = true;
	_e.window_field = field;
	_e.window_sectors = 0;
	_stats.windows++;

	if (field == 0) {
		_e.window_end = _e.frame_at + period;
		return;
	}

	const uint32_t now = _clock();

	_e.window_end = _e.frame_at + first;
	while ((int32_t)(_e.window_end - now) <= 0) {
		_e.window_end += field;
	}
}

// Whether a sector may be begun now: the update's sectors aren't all taken, and the window is open and the take ends
// before it does by what the last ones cost (before a take has been measured, one sector a window); or the read has
// starved; or the program waits for it (cd_read_wait()).
static bool
_fits(void)
{
	if (_e.blocked) {
		return true;
	}
	if (_e.budget == 0) {
		return false;
	}
	if (_e.starved) {
		return true;
	}
	if (!_e.window) {
		return false;
	}

	int32_t left = (int32_t)(_e.window_end - _clock());

	// The V blank has gone by, and the program would have come for its next frame: it waits for a later one (a game
	// held at 30 frames a second), and the window goes on to it.
	if (_e.window_field != 0 && left <= -(int32_t)_e.slack_ticks) {
		while (left <= 0) {
			_e.window_end += _e.window_field;
			left += (int32_t)_e.window_field;
		}
		_e.window_sectors = 0;
	}

	const uint32_t cost = _e.cost[_e.memory];

	if (cost == 0) {
		return _e.window_sectors == 0;
	}
	return left >= (int32_t)cost;
}

// Nothing to do until something asks: compare B set CLOCK_TICKS ahead, or where the window goes on past a V blank, if
// that is sooner. A tick can't turn its own interrupt off (cpu_frt.c's handler turns it back on after the tick), so a
// parked timer ticks every CLOCK_TICKS, finds nothing and carries the clock; cd_read_update() turns it off once nothing
// is queued.
static void
_park(void)
{
	uint32_t ticks = CLOCK_TICKS;

	if (_e.phase == PHASE_SLICE && _e.window && _e.window_field != 0 && _e.budget != 0) {
		const int32_t on = (int32_t)(_e.window_end + _e.slack_ticks - _clock());

		if (on < CLOCK_TICKS) {
			ticks = (on > 0) ? (uint32_t)on : 0;
		}
	}
	_arm(ticks);
	_e.parked = true;
}

// One of a sector's figures, the longest of the last ones, with a new one: a shorter one takes a part of it off.
static uint32_t
_longest(uint32_t longest, uint32_t took)
{
	const uint32_t decayed = longest - (longest / COST_DECAY);

	return (took > decayed) ? took : decayed;
}

// ---------- The queue ----------

// Whether it was there.
static bool
_unlink(cd_read_t **list, cd_read_t *read)
{
	for (cd_read_t **at = list; *at != NULL; at = &(*at)->next) {
		if (*at == read) {
			*at = read->next;
			read->next = NULL;
			return true;
		}
	}
	return false;
}

// Out of the ones ended and not told, whichever of the two lists has it: whether one had it.
static bool
_untold(cd_read_t *read)
{
	return _unlink(&_ended, read) || _unlink(&_telling, read);
}

// Whether the read is the engine's still: queued, being read or set aside.
static bool
_live(const cd_read_t *read)
{
	const cd_read_state_t state = read->state;

	return state == CD_READ_STATE_QUEUED || state == CD_READ_STATE_READING;
}

static void
_append(cd_read_t **list, cd_read_t *read)
{
	cd_read_t **at = list;

	while (*at != NULL) {
		at = &(*at)->next;
	}
	read->next = NULL;
	*at = read;
}

// Into the queue, the highest priority first: after those of its own, which were started before it, or ahead of them
// if it has begun already and was set aside.
static void
_enqueue(cd_read_t *read, bool begun)
{
	cd_read_t **at = &_queue;

	while (*at != NULL && ((*at)->priority > read->priority || (!begun && (*at)->priority == read->priority))) {
		at = &(*at)->next;
	}
	read->next = *at;
	*at = read;
}

// The read has ended: out of the queue, if it was there, and into the ones to tell.
static void
_end(cd_read_t *read, cd_read_state_t state, int32_t error)
{
	(void)_unlink(&_queue, read);
	read->error = error;
	read->state = state;
	_append(&_ended, read);

	if (state == CD_READ_STATE_DONE) {
		_stats.done++;
	} else if (state == CD_READ_STATE_CANCELLED) {
		_stats.cancelled++;
	} else {
		_stats.failed++;
	}
}

// ---------- The engine ----------

// The sectors of the range asked for that haven't come.
static uint32_t
_range_left(void)
{
	return _e.requested - _e.taken - _e.buffered;
}

static void
_phase(phase_t phase)
{
	_e.phase = phase;
	_e.waited = 0;
	_e.waited_at = cpu_frt_count_get();
}

// The ticks the phase has waited, added to at each look: looks come far closer than the FRT's turn.
static uint32_t
_waited(void)
{
	const uint16_t now = cpu_frt_count_get();

	_e.waited += (uint16_t)(now - _e.waited_at);
	_e.waited_at = now;
	return _e.waited;
}

// The read the drive works for can go no further: it ends with this status, and the drive and partition are let go.
static uint32_t
_fail(int32_t status)
{
	if (_e.read != NULL && _e.read->state == CD_READ_STATE_READING) {
		_end(_e.read, CD_READ_STATE_FAILED, status);
	}
	_e.read = NULL;
	_phase(PHASE_HALT);
	return STEP_NOW;
}

// Whether a read of a higher priority than the one under way waits for it. One taken back has ended already, and is let
// go at the next step: it is in the list of those to tell, so it can't go back into the queue.
static bool
_higher_waits(void)
{
	return _queue != NULL && _e.read != NULL && _e.read->state == CD_READ_STATE_READING &&
	    _queue->priority > _e.read->priority;
}

// Whether the read under way gives the drive up now to the ones that go before it: what was asked of the drive for it
// has been taken, it has taken a range since they began to wait (one asked with CD_READ_RANGE_LOW sectors still in the
// partition is that much more), or one of them asked for the drive at once.
static bool
_gives_way(void)
{
	if (!_higher_waits()) {
		return false;
	}
	if (_range_left() + _e.buffered == 0 || _e.taken - _e.behind_from >= CD_READ_RANGE_SECTORS) {
		return true;
	}
	for (const cd_read_t *read = _queue; read != NULL && read->priority > _e.read->priority; read = read->next) {
		if (read->cut) {
			return true;
		}
	}
	return false;
}

// The read under way set aside: back in the queue, still READING, the first of its priority. The drive is stopped if
// it still reads for it, and the partition emptied: the sectors in it are read again when the read goes on.
static uint32_t
_give_way(void)
{
	cd_read_t * const read = _e.read;

	_e.read = NULL;
	read->wait_at = _clock();
	read->passed = true;
	_enqueue(read, true);
	_stats.aside++;
	_phase(PHASE_HALT);
	return STEP_NOW;
}

// The next range, if the last has come whole and there are sectors after it; then the drive is asked for what hasn't
// come of it.
static uint32_t
_ask(void)
{
	if (_range_left() == 0 && _e.requested < _e.count) {
		const uint32_t rest = _e.count - _e.requested;

		_e.requested += (rest < CD_READ_RANGE_SECTORS) ? rest : CD_READ_RANGE_SECTORS;
	}
	_phase(PHASE_CONNECT);
	return STEP_NOW;
}

// What comes after the partition was looked at, or a sector taken.
static uint32_t
_next(void)
{
	// The next range is asked for once the last has come whole and few are left of it, as codec/stream.c does: the
	// drive goes on while these are taken.
	if (_e.ours && _range_left() == 0) {
		_e.ours = false;
	}
	if (_higher_waits()) {
		// Another read goes before this one: the drive is asked for nothing more for it, and what it was asked for is
		// taken first, unless this one gives way at once.
		if (!_e.ours) {
			_e.requested = _e.taken + _e.buffered;
		}
		if (_gives_way()) {
			return _give_way();
		}
	} else {
		if (!_e.ours && _e.requested < _e.count && _range_left() == 0 && _e.buffered <= CD_READ_RANGE_LOW) {
			return _ask();
		}
		// The drive stopped before the range's end (another read took it, #682's yield), and is asked for the rest.
		if (!_e.ours && _range_left() != 0) {
			return _ask();
		}
	}
	// Outside the window nothing more is done, not even a look at the partition: the program's frame is the CPU's.
	if (!_fits()) {
		_phase(PHASE_SLICE);
		return STEP_PARK;
	}
	if (_e.buffered != 0) {
		_phase(PHASE_GET);
		return STEP_NOW;
	}
	// It is the drive the read waits for, not a window.
	_e.fed_at = _clock();
	_phase(PHASE_DRIVE_WAIT);
	return _e.drive_ticks;
}

// The partition's count is CR4: only this code takes sectors out, and no more come than were asked for.
static uint32_t
_counted(void)
{
	const uint32_t count = _e.answer[3];
	const uint16_t now = cpu_frt_count_get();

	_e.quiet += (uint16_t)(now - _e.quiet_at);
	_e.quiet_at = now;

	if (count < _e.buffered || count > _e.requested - _e.taken) {
		_stats.read_again++;
		_e.again = true;
		_phase(PHASE_HALT);
		return STEP_NOW;
	}
	if (count != _e.buffered) {
		_e.quiet = 0;
	}
	_e.buffered = count;

	if (_e.buffered == 0 && _e.ours && _range_left() != 0 && _e.quiet >= _e.quiet_ticks) {
		_phase(PHASE_QUIET_STATUS);
		return STEP_NOW;
	}
	return _next();
}

// The transfer of a sector has ended: it counts if it was copied, and the read ends with its last.
static uint32_t
_ended_transfer(void)
{
	const bool starved = _e.starved_take;

	cd_block_hirq_clear(DRDY);
	_e.starved_take = false;

	if (_e.failing != 0) {
		const int32_t status = _e.failing;

		_e.failing = 0;
		return _fail(status);
	}
	if (_e.again) {
		// The DMAC was halted in the middle of it (_copy_look()): the partition is emptied and the sector read again.
		_phase(PHASE_HALT);
		return STEP_NOW;
	}

	if (_e.copied) {
		const uint16_t now = cpu_frt_count_get();

		_e.master_sum += (uint16_t)(now - _e.master_at);
		_e.master_at = now;
		_stats.master = _longest(_stats.master, _e.master_sum);

		_e.copied = false;
		_e.taken++;
		_e.buffered--;
		if (_e.budget != 0) {
			_e.budget--;
		}
		_e.quiet = 0;
		_e.fed_at = _clock();
		_stats.sectors++;
		if (starved) {
			_stats.starved++;
		}
	}

	cd_read_t * const read = _e.read;

	if (read->state != CD_READ_STATE_READING) {
		// Taken back while its sector was taken.
		_e.read = NULL;
		_phase(PHASE_HALT);
		return STEP_NOW;
	}
	if (_e.taken == _e.count) {
		// The range asked for was the sequence's last, and all of it has come: the drive stopped by itself.
		_e.ours = false;
		_end(read, CD_READ_STATE_DONE, 0);
		_e.read = NULL;
		_phase(PHASE_IDLE);
		return STEP_NOW;
	}
	if (_e.buffered != 0) {
		return _next();
	}
	_phase(PHASE_COUNT);
	return STEP_NOW;
}

// ---------- A sector's copy ----------

// The bytes of the sector being taken that are the read's, and the first of them in the sector.
static uint32_t
_sector_bytes(uint32_t *head)
{
	const uint32_t want = _e.read->length - _e.read->bytes;

	*head = (_e.taken == 0) ? _e.skip : 0;
	return (SECTOR_SIZE - *head < want) ? SECTOR_SIZE - *head : want;
}

// Whether the DMAC can move a sector to these words now. It reaches the external memories, not the cache used as RAM
// (SH7604 9.5, p. 285), so an address outside the cached and cache-through partitions is the CPU's; and so is a sector
// that finds the channel in use by the program, or the DMAC halted (an NMI, an address error, DME off) while the other
// channel has a transfer to go: turning the DMAC on again would set that one going too (9.3.8, p. 283).
static bool
_dma_free(const uint16_t *words)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const uint32_t partition = (uintptr_t)words & CPU_ADDRESS_PARTITION_MASK;

	if (_config.copy != CD_READ_COPY_DMA || _e.halted ||
	    (partition != CPU_CACHE && partition != CPU_CACHE_THROUGH)) {
		return false;
	}
	if ((regs->channels[CD_READ_DMAC_CHANNEL].chcrn & (CHCR_TE | CHCR_DE)) == CHCR_DE) {
		return false;
	}
	if ((regs->dmaor & (DMAOR_AE | DMAOR_NMIF | DMAOR_DME)) != DMAOR_DME) {
		if ((regs->channels[DMAC_CHANNEL_OTHER].chcrn & (CHCR_TE | CHCR_DE)) == CHCR_DE) {
			return false;
		}
		cpu_dmac_enable();
	}
	return true;
}

// The sector's words from the data port to these, one read and one write each, as the CPU's copy makes them: the same
// address and the same size, which is what the console has read its files with. Cycle-steal: the bus goes back to the
// CPU after each word (SH7604 9.3.4, p. 255), and it refreshes the memories, which a burst wouldn't let it (p. 256).
//? Longwords would halve the bus cycles: a longword read of the data port isn't measured on the console.
static void
_dma_start(uint16_t *words)
{
	const cpu_dmac_cfg_t cfg = {
		.channel = CD_READ_DMAC_CHANNEL,
		.src_mode = CPU_DMAC_SOURCE_FIXED,
		.src = CD_BLOCK(DTR),
		.dst_mode = CPU_DMAC_DESTINATION_INCREMENT,
		.dst = CPU_CACHE_THROUGH | (uintptr_t)words,
		.len = SECTOR_SIZE,
		.stride = CPU_DMAC_STRIDE_2_BYTES,
		.bus_mode = CPU_DMAC_BUS_MODE_CYCLE_STEAL,
		.ihr = NULL,
		.ihr_work = NULL
	};

	// What the compiler still holds of the memory is written before the DMAC writes there.
	__asm__ volatile ("" : : : "memory");
	cpu_dmac_channel_config_set(&cfg);
	cpu_dmac_channel_start(CD_READ_DMAC_CHANNEL);
}

// The transfer stopped where it is: nothing more is written once this returns. CHCR is read back, so DE is off (SH7604
// 7.11.2, pp. 210-211), and then a word of memory: the bus comes back to the CPU once the DMAC has ended the word it
// had begun, its read and its write (9.3.4, p. 255).
static void
_dma_stop(void)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_dmac_channel_stop(CD_READ_DMAC_CHANNEL);
	(void)regs->channels[CD_READ_DMAC_CHANNEL].chcrn;
	(void)*(volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)_bounce);
}

// The transfer leaves the read's buffer, which is the program's again once this returns: what is left of the sector
// goes to _bounce, so the data port is read to its end as for any other sector.
static void
_dma_aside(void)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	_dma_stop();
	_e.words = _bounce;

	// Ended already (TE): nothing is left, and a count of 0 would be the longest one (9.2.3, p. 236).
	if ((regs->channels[CD_READ_DMAC_CHANNEL].chcrn & CHCR_TE) == 0 &&
	    regs->channels[CD_READ_DMAC_CHANNEL].tcrn != 0) {
		regs->channels[CD_READ_DMAC_CHANNEL].darn = CPU_CACHE_THROUGH | (uintptr_t)_bounce;
		cpu_dmac_channel_start(CD_READ_DMAC_CHANNEL);
	}
}

// The mask a step runs at: copy_level, or the mask of what its tick stopped where that is higher, for that code may count
// on what it holds.
static uint8_t
_level(void)
{
	return (_config.copy_level > _e.under) ? _config.copy_level : _e.under;
}

// The CPU's copy: every word read out, with the interrupts above copy_level taken meanwhile, the one long piece of a
// tick.
static void
_copy_cpu(void)
{
	uint16_t * const words = _e.words;
	const uint8_t mask = cpu_intc_mask_get();
	const uint8_t level = _level();

	if (level < mask) {
		cpu_intc_mask_set(level);
	}

	cd_block_words_read(words, SECTOR_WORDS);

	cpu_intc_mask_set(mask);
}

// Whether the address is in [first, first + size) of physical memory, by either of the CPU's partitions.
static bool
_within(const void *address, uint32_t first, uint32_t size)
{
	return ((uintptr_t)address & ~CPU_ADDRESS_PARTITION_MASK) - first < size;
}

// Where a buffer is, for what a take costs there (COST_*).
static uint8_t
_memory_of(const void *address)
{
	if (_within(address, SOUND_RAM_FIRST, SCSP_SOUND_RAM_SIZE)) {
		return COST_SOUND;
	}
	return _within(address, VDP_FIRST, VDP_SIZE) ? COST_VDP : COST_MEMORY;
}

// Whether the memory takes no byte access: sound RAM (ST-077-R2 3.1, caution (1), p. 19) and colour RAM (ST-058-R2 1.2,
// p. 3: "Access in bytes is not allowed"). The VDP1's and the VDP2's VRAM take bytes (ST-013-R3 p. 19; ST-058-R2 1.2).
static bool
_words_only(const void *address)
{
	return _within(address, SOUND_RAM_FIRST, SCSP_SOUND_RAM_SIZE) || _within(address, COLOR_RAM_FIRST, COLOR_RAM_SIZE);
}

// The read's bytes of a sector that went to _bounce, to its buffer. Sound RAM and colour RAM take no bytes
// (_words_only()), and memcpy() writes them: there they go in words, with the interrupts above copy_level taken
// meanwhile, as in _copy_cpu(), for a sector's writes take the SCSP 0.7 ms. A word only half the read's, at an odd end,
// is written with the other byte it had, read past the cache.
static void
_bounce_out(uint8_t *to, const uint8_t *from, uint32_t bytes)
{
	if (!_words_only(to)) {
		memcpy(to, from, bytes);
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();
	const uint8_t level = _level();

	if (level < mask) {
		cpu_intc_mask_set(level);
	}

	for (uint32_t i = 0; i < bytes; ) {
		const uintptr_t at = (uintptr_t)to + i;
		volatile uint16_t * const word = (volatile uint16_t *)(at & ~(uintptr_t)1);
		const volatile uint16_t * const had = (const volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)word);

		if ((at & 1) != 0) {
			*word = (uint16_t)((*had & 0xFF00) | from[i]);
			i++;
		} else if (i + 1 == bytes) {
			*word = (uint16_t)((from[i] << 8) | (*had & 0x00FF));
			i++;
		} else {
			*word = (uint16_t)((from[i] << 8) | from[i + 1]);
			i += 2;
		}
	}

	cpu_intc_mask_set(mask);
}

// The sector is whole where its words went: the take's cost, from its command's send to here, the interrupts taken in
// a CPU's copy included, and its bytes in the read's buffer, unless the read was taken back meanwhile. A starved read's
// take goes beside the program's work, which makes it longer than one in the idle: it may bring the cost down, or a
// single long take would keep every window too short for good, but not up.
static void
_copied(bool dma)
{
	cd_read_t * const read = _e.read;

	if (read->state == CD_READ_STATE_READING) {
		uint32_t head;
		const uint32_t bytes = _sector_bytes(&head);

		if (_e.words == _bounce) {
			_bounce_out((uint8_t *)read->buffer + read->bytes, (const uint8_t *)_bounce + head, bytes);
		}
		read->bytes += bytes;
	}

	uint32_t * const kept = &_e.cost[_e.memory];
	const uint32_t cost = _longest(*kept, _clock() - _e.take_at);

	if (!_e.starved_take || *kept == 0 || cost < *kept) {
		*kept = cost;
	}
	_stats.cost = *kept;

	if (dma) {
		_stats.dma++;
	} else {
		_stats.cpu++;
		_e.halted = false;
	}
	_e.copied = true;
}

// The data port holds the sector: the DMAC is started on it, or the CPU copies it here. It goes to the read's buffer if
// all of it is the read's and the words land there, else to _bounce first; one of a read taken back since its command
// goes no further than _bounce.
static uint32_t
_copy_begin(void)
{
	cd_read_t * const read = _e.read;

	_e.words = _bounce;
	if (read->state == CD_READ_STATE_READING) {
		uint8_t * const to = (uint8_t *)read->buffer + read->bytes;
		uint32_t head;

		if (_sector_bytes(&head) == SECTOR_SIZE && ((uintptr_t)to & 1) == 0) {
			_e.words = (uint16_t *)to;
		}
	}

	if (_dma_free(_e.words)) {
		// The phase's wait is the transfer's length, so it begins first.
		_phase(PHASE_COPY);
		_dma_start(_e.words);
		return STEP_NOW;
	}

	_copy_cpu();
	_copied(false);
	_phase(PHASE_END);
	return STEP_NOW;
}

// The DMAC's transfer looked at: ended, or the ticks to the next look. A look while it runs reads only the SH-2's own
// registers. The first is made at once (the native makes the whole transfer as CHCR is written), the next when the last
// ones were about to end, and from a count past its half the one after comes at the end, so the length is known to a
// few counts.
static uint32_t
_copy_look(void)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	const uint32_t chcr = regs->channels[CD_READ_DMAC_CHANNEL].chcrn;
	const uint32_t waited = _waited();

	if ((chcr & CHCR_TE) != 0) {
		_stats.transfer = _longest(_stats.transfer, waited);

		// The DMAC wrote behind the cache: the words' lines are dropped now that they are written, those the program
		// loaded meanwhile with what it keeps beside the buffer too. The cache writes through, so nothing is lost with
		// them. The compiler reads the memory again as well.
		__asm__ volatile ("" : : : "memory");
		// The sector's words dropped from the master's cache (#925); the purge runs from the cache (#931).
		cpu_cache_area_purge(_e.words, SECTOR_SIZE);
		_copied(true);
		_phase(PHASE_END);
		return STEP_NOW;
	}

	if ((chcr & CHCR_DE) == 0 || (regs->dmaor & (DMAOR_AE | DMAOR_NMIF | DMAOR_DME)) != DMAOR_DME ||
	    waited >= _e.copy_max_ticks) {
		// Halted: an NMI (the console's reset button), an address error, DME turned off, or the channel taken. The data
		// port may have given a word that was never written (DME off aborts at the end of a bus cycle, SH7604 9.3.8,
		// p. 284), so the rest isn't taken from where it is: the sector is read again, and copied by the CPU.
		_dma_stop();
		_stats.read_again++;
		_e.halted = true;
		_e.again = true;
		_phase(PHASE_END);
		return STEP_NOW;
	}

	const uint32_t left = regs->channels[CD_READ_DMAC_CHANNEL].tcrn;
	const uint32_t moved = SECTOR_WORDS - left;
	uint32_t next = _e.answer_ticks;

	if (moved >= SECTOR_WORDS / 2) {
		next = (left * waited / moved) + _e.arm_min_ticks;
	} else {
		const uint32_t about = (_stats.transfer != 0) ? _stats.transfer - (_stats.transfer / COST_DECAY) :
		    _e.copy_first_ticks;

		if (about > waited + next) {
			next = about - waited;
		}
	}
	return (next < CLOCK_TICKS) ? next : CLOCK_TICKS;
}

// The answer to the command sent, in _e.answer.
static uint32_t
_answered(void)
{
	const uint8_t status = (uint8_t)(_e.answer[0] >> 8);

	if (_e.refreshing) {
		// The refused command goes again, whatever the drive says.
		_e.refreshing = false;
		_e.refresh = false;
		return STEP_NOW;
	}

	if ((status == CD_STATUS_REJECT) || ((status & CD_STATUS_WAIT) != 0)) {
		// Sent again by the phase's action, a few times.
		if (++_e.tries < COMMAND_TRIES) {
			_e.refresh = (_e.phase == PHASE_RESET) || (_e.phase == PHASE_CONNECT);
			return _e.answer_ticks;
		}
		_e.tries = 0;
		switch (_e.phase) {
		case PHASE_HALT:
		case PHASE_HALT_STATUS:
			// The drive won't say: the partition is reset anyway, and the drive is no longer taken for reading the
			// range (a read that goes on asks for it again, _ask()).
			_e.ours = false;
			_phase(PHASE_RESET);
			return STEP_NOW;
		case PHASE_RESET:
			// The partition can't be emptied: what was in it can't be told from what comes.
			_e.again = false;
			if (_e.read != NULL && _e.read->state == CD_READ_STATE_READING) {
				_end(_e.read, CD_READ_STATE_FAILED, status);
			}
			_e.read = NULL;
			_phase(PHASE_IDLE);
			return STEP_NOW;
		case PHASE_END:
			// The transfer can't be ended: whether the sector was deleted isn't known.
			_e.copied = false;
			return _fail(status);
		default:
			return _fail(status);
		}
	}
	_e.tries = 0;

	switch (_e.phase) {
	case PHASE_RESET:
		_phase(PHASE_RESET_ESEL);
		return STEP_NOW;

	case PHASE_CONNECT:
		_phase(PHASE_PLAY);
		return STEP_NOW;

	case PHASE_PLAY:
		_e.ours = true;
		_e.quiet = 0;
		_e.quiet_at = cpu_frt_count_get();
		return _next();

	case PHASE_COUNT:
		return _counted();

	case PHASE_GET:
		_phase(PHASE_DATA);
		return STEP_NOW;

	case PHASE_END:
		return _ended_transfer();

	case PHASE_HALT:
		_e.halt_tries = 0;
		_phase(PHASE_HALT_STATUS);
		return _e.answer_ticks;

	case PHASE_HALT_STATUS:
		if (__cd_block_status_stopped(status) || ++_e.halt_tries >= CD_BLOCK_HALT_TRIES) {
			_e.ours = false;
			_phase(PHASE_RESET);
			return STEP_NOW;
		}
		return _e.answer_ticks;

	case PHASE_QUIET_STATUS:
		if (__cd_block_status_stopped(status)) {
			// It stopped with sectors of the range still to come: they are asked for again.
			_stats.resumed++;
			_e.ours = false;
			return _next();
		}
		_e.quiet = 0;
		_phase(PHASE_DRIVE_WAIT);
		return _e.drive_ticks;

	default:
		return STEP_NOW;
	}
}

// The read has the drive, for the first time or again: how long it waited for it, where another read went first.
static void
_waited_for(cd_read_t *read)
{
	const uint32_t waited = _clock() - read->wait_at;

	if (read->passed) {
		if (waited > _stats.behind) {
			_stats.behind = waited;
		}
	} else if (read->held && waited > _stats.held) {
		_stats.held = waited;
	}
	read->passed = false;
	read->held = false;
}

// One step: an answer read, or the phase's action. Returns the ticks to the next step, STEP_NOW or STEP_PARK.
static uint32_t
_step(void)
{
	if (_e.sent) {
		if ((_hirq() & CMOK) == 0) {
			const uint16_t now = cpu_frt_count_get();

			_e.sent_waited += (uint16_t)(now - _e.sent_at);
			_e.sent_at = now;
			if (_e.sent_waited < _e.answer_max_ticks) {
				return _e.answer_ticks;
			}
			// No answer: the read fails, and the next command goes once the CD block answers (_send()).
			_e.sent = false;
			return _fail(CD_READ_STATUS_TIMEOUT);
		}
		_e.answer[0] = MEMORY_READ(16, CD_BLOCK(CR1));
		_e.answer[1] = MEMORY_READ(16, CD_BLOCK(CR2));
		_e.answer[2] = MEMORY_READ(16, CD_BLOCK(CR3));
		_e.answer[3] = MEMORY_READ(16, CD_BLOCK(CR4));
		_e.sent = false;
		return _answered();
	}

	// A read taken back stops at the next command, but never between a sector's Get Then Delete and its End Data
	// Transfer, nor while the drive is let go.
	switch (_e.phase) {
	case PHASE_DATA:
	case PHASE_COPY:
	case PHASE_END:
	case PHASE_HALT:
	case PHASE_HALT_STATUS:
	case PHASE_RESET:
	case PHASE_RESET_ESEL:
	case PHASE_IDLE:
		break;
	default:
		if (_e.read != NULL && _e.read->state != CD_READ_STATE_READING) {
			_e.read = NULL;
			_phase(PHASE_HALT);
		}
		break;
	}

	const uint16_t partition = CD_READ_PARTITION << 8;

	switch (_e.phase) {
	case PHASE_IDLE:
		if (_e.read != NULL) {
			// After a reset that kept the read (_e.again).
			return _next();
		}
		if (_queue == NULL) {
			return STEP_PARK;
		}
		{
			cd_read_t * const read = _queue;

			_queue = read->next;
			read->next = NULL;
			_e.read = read;
			_e.first = read->offset / SECTOR_SIZE;
			_e.skip = read->offset % SECTOR_SIZE;
			_e.count = (_e.skip + read->length + SECTOR_SIZE - 1) / SECTOR_SIZE;
			// One set aside goes on from its bytes: whole sectors, the first without its skip.
			_e.taken = (read->bytes == 0) ? 0 : (_e.skip + read->bytes) / SECTOR_SIZE;
			_e.requested = _e.taken;
			_e.memory = _memory_of(read->buffer);
			_e.buffered = 0;
			_e.ours = false;
			_e.again = false;
			_e.copied = false;
			_e.failing = 0;
			_e.fed_at = _clock();
			_e.starved = false;
			_e.starved_take = false;
			_waited_for(read);
			read->state = CD_READ_STATE_READING;
		}
		// The partition may hold what a read taken back left in it.
		_phase(PHASE_RESET);
		return STEP_NOW;

	case PHASE_RESET:
		if (_e.refresh) {
			_e.refreshing = _send(CMD_GET_STATUS << 8, 0, 0, 0, 0);
			return _e.answer_ticks;
		}
		// Reset Selector of the partition alone (flags 0): its sectors deleted, its filter kept.
		(void)_send(CMD_RESET_SELECTOR << 8, 0, partition, 0, EFLS | ESEL);
		return _e.answer_ticks;

	case PHASE_RESET_ESEL:
		if ((_hirq() & ESEL) == 0 && _waited() < _e.esel_ticks) {
			return _e.answer_ticks;
		}
		if (_e.again) {
			// The sequence goes on from the sector after the last one taken.
			_e.again = false;
			_e.requested = _e.taken;
			_e.buffered = 0;
		}
		if (_e.read == NULL || _e.read->state != CD_READ_STATE_READING) {
			_e.read = NULL;
			_phase(PHASE_IDLE);
			return STEP_NOW;
		}
		return _next();

	case PHASE_CONNECT:
		if (_e.refresh) {
			_e.refreshing = _send(CMD_GET_STATUS << 8, 0, 0, 0, 0);
			return _e.answer_ticks;
		}
		(void)_send(CMD_CONNECT << 8, 0, partition, 0, ESEL);
		return _e.answer_ticks;

	case PHASE_PLAY: {
		// From the sector after the last one in the partition, the rest of the range.
		const fad_t fad = _e.read->fad + _e.first + _e.taken + _e.buffered;
		const uint32_t left = _range_left();

		if (left == 0) {
			_phase(PHASE_COUNT);
			return STEP_NOW;
		}

		(void)_send((uint16_t)((CMD_PLAY << 8) | PLAY_FAD | ((fad >> 16) & 0x7F)), (uint16_t)fad,
		    (uint16_t)(PLAY_FAD | ((left >> 16) & 0x7F)), (uint16_t)left, PEND | CSCT);
		return _e.answer_ticks;
	}

	case PHASE_DRIVE_WAIT:
		_phase(PHASE_COUNT);
		return STEP_NOW;

	case PHASE_COUNT:
		(void)_send(CMD_SECTOR_NUMBER << 8, 0, partition, 0, 0);
		return _e.answer_ticks;

	case PHASE_BLANK:
		// The blank has gone by, and maybe the window, or another read has come.
		if (_gives_way()) {
			return _give_way();
		}
		if (!_fits()) {
			_phase(PHASE_SLICE);
			return STEP_PARK;
		}
		_phase(PHASE_GET);
		return STEP_NOW;

	case PHASE_GET: {
		const uint32_t blank = _blank_wait();

		if (blank != 0) {
			_phase(PHASE_BLANK);
			return blank;
		}

		// One sector for each command, the partition's oldest (#392). Its take is timed from here, and the master's
		// time.
		const uint16_t from = cpu_frt_count_get();

		if (_send(CMD_GET_DELETE << 8, 0, partition, 1, EHST | DRDY)) {
			_e.take_at = _clock();
			_e.window_sectors++;
			// The starved read has its sector; a refused command, sent again, is still for that one.
			if (_e.starved) {
				_e.starved = false;
				_e.starved_take = true;
			}
			_e.master_sum = 0;
			_e.master_at = from;
		}
		return _e.answer_ticks;
	}

	case PHASE_DATA:
		if ((_hirq() & DRDY) != 0) {
			return _copy_begin();
		}
		if (_waited() < _e.data_ticks) {
			return _e.answer_ticks;
		}
		// The sector never came: the transfer is ended all the same, and the read fails.
		_e.failing = CD_READ_STATUS_TIMEOUT;
		_phase(PHASE_END);
		return STEP_NOW;

	case PHASE_COPY:
		return _copy_look();

	case PHASE_END:
		(void)_send(CMD_END_TRANSFER << 8, 0, 0, 0, 0);
		return _e.answer_ticks;

	case PHASE_HALT:
		if (!_e.ours || _range_left() == 0) {
			_e.ours = false;
			_phase(PHASE_RESET);
			return STEP_NOW;
		}
		// Seek Disc's "hold the pickup where it is", as codec/stream.c's _drive_halt(). //? That no sector comes
		// after the drive says it stopped isn't in any manual we have.
		(void)_send((uint16_t)((CMD_SEEK << 8) | ((SEEK_PAUSE >> 16) & 0xFF)), (uint16_t)SEEK_PAUSE, 0, 0, 0);
		return _e.answer_ticks;

	case PHASE_HALT_STATUS:
	case PHASE_QUIET_STATUS:
		(void)_send(CMD_GET_STATUS << 8, 0, 0, 0, 0);
		return _e.answer_ticks;

	case PHASE_SLICE:
		if (_gives_way()) {
			return _give_way();
		}
		if (!_fits()) {
			return STEP_PARK;
		}
		_phase(PHASE_COUNT);
		return STEP_NOW;
	}
	return STEP_PARK;
}

// A tick's steps, a few at most: their last says the ticks to the next tick.
//
// The timer's interrupt is at level 15, the V blank's, so a tick would hold every other handler until it returned: 87 us
// on the native, 1.4 lines. The V-blank-in's came too late to write VBE (#982, VDP1_VBE_DOTS, #977), and an H-blank-in's
// was a quarter of a line late or more in 6 of 100 lines of a read (#996). So the steps run with the mask at copy_level:
// every interrupt above it takes the CPU from them, as if the read were an interrupt of that level. Compare B's
// interrupt is off while a tick runs (cpu_frt.c), so it can't come in again, and no handler may call cd_read_*()
// (cd-block/read.h). The compare is armed back at level 15: it writes OCRB through TEMP, which a handler that reads FRC
// would overwrite (#837). A copy_level of 15 keeps the tick whole.
static uint32_t
_steps(void)
{
	const uint8_t mask = cpu_intc_mask_get();
	const uint8_t level = _level();

	if (level < mask) {
		cpu_intc_mask_set(level);
	}

	uint32_t next = STEP_NOW;

	for (uint32_t i = 0; i < TICK_STEPS && next == STEP_NOW; i++) {
		next = _step();
	}

	cpu_intc_mask_set(mask);
	return next;
}

// The FRT's compare B: a few steps, and the next tick set.
//
// A tick that stopped another handler, one above copy_level, comes back a moment later instead: that handler would wait for
// it, and so would every other of the SCU's, for the BIOS's trampoline keeps them masked in IMS until the handler
// returns, whatever the CPU's mask is. An H-blank-in handler stopped so by a tick of the CPU's copy held the next one
// 24,740 cycles (#996). HELD_TRIES bounds it: a program may run at such a level for long, and its reads go on.
static void
_tick(void)
{
	const uint16_t from = cpu_frt_count_get();
	uint32_t next;

	(void)_clock();
	_stats.ticks++;
	_e.master_at = from;

	_e.under = __cpu_frt_oci_level_get();
	if (_e.under > _config.copy_level && _e.held_tries < HELD_TRIES) {
		_e.held_tries++;
		next = _e.held_ticks;
	} else {
		_e.held_tries = 0;
		next = _steps();
	}
	_e.under = 0;

	if (next == STEP_PARK) {
		_park();
	} else {
		_arm(next);
	}
	// A tick is far shorter than the FRT's turn (65536 counts, 19.5 ms at phi/8 in 320 mode): 16 bits hold it.
	const uint16_t to = cpu_frt_count_get();

	_stats.frt += (uint16_t)(to - from);
	_e.master_sum += (uint16_t)(to - _e.master_at);
}

// ---------- The other reads ----------

static void _live_wait(const cd_read_t *read, uint32_t fields, uint32_t *left);

// A blocking read while something has to go on (_keeper): a read of the queue, before every other but the keeper's own,
// waited for here. False where it can't be one, and then it is made as with no keeper.
static bool
_queued_read(fad_t fad, void *output_buffer, uint32_t length, int *ret)
{
	// The reads go by the timer's interrupt, at level 15: with that level masked none would ever end.
	if (cpu_intc_mask_get() >= 15) {
		return false;
	}

	cd_read_t read = {
		.fad = fad,
		.length = length,
		.buffer = output_buffer,
		.priority = __CD_READ_PRIORITY_BLOCKING,
		.cut = true
	};

	if (cd_read_start(&read) != CD_READ_OK) {
		return false;
	}

	uint32_t left = 0;

	_live_wait(&read, 0, &left);
	*ret = (read.state == CD_READ_STATE_DONE) ? 0 :
	    ((read.error != 0) ? (int)read.error : CD_BLOCK_ERROR_TIMEOUT);
	cd_read_release(&read);
	return true;
}

// cd_block_sector_read() and cd_block_sectors_read() while a read is queued: the sector being taken is ended, the
// drive stopped, the read made as those calls make it with no hook, and the drive given back (cd-block.h). With a
// keeper it is a read of the queue instead, so what the keeper reads goes on.
static int
_hook(fad_t fad, void *output_buffer, uint32_t length)
{
	int queued;

	if (_keeper != NULL && _queued_read(fad, output_buffer, length, &queued)) {
		return queued;
	}

	_stop();

	// To a step with no command out, past any sector being taken. The master spins here, a transfer of the DMAC's
	// included, so all of it is its time.
	_e.master_at = cpu_frt_count_get();
	for (uint32_t i = 0; i < YIELD_STEPS; i++) {
		if (!_e.sent && _e.phase != PHASE_DATA && _e.phase != PHASE_COPY && _e.phase != PHASE_END) {
			break;
		}
		(void)_step();
	}

	if (_e.ours && _range_left() != 0) {
		// Stopped, as the stream stops it (codec/stream.c's _drive_halt()).
		__cd_block_drive_halt();
	}
	_e.ours = false;

	cd_block_read_hook_set(NULL);
	const int ret = cd_block_sectors_read(fad, output_buffer, length);
	cd_block_read_hook_set(_hook);

	if (_e.read != NULL) {
		_stats.yielded++;

		switch (_e.phase) {
		case PHASE_HALT:
		case PHASE_HALT_STATUS:
		case PHASE_RESET:
		case PHASE_RESET_ESEL:
		case PHASE_IDLE:
			break;
		default:
			// Looked at again: what came before the drive stopped, then the rest asked for (_next()).
			_phase(PHASE_COUNT);
			break;
		}
	}

	if (cd_read_busy()) {
		_arm(_e.arm_min_ticks);
	}
	return ret;
}

// ---------- The program's calls ----------

int32_t
cd_read_config_set(const cd_read_config_t *config)
{
	if (config == NULL ||
	    config->sectors_per_update == 0 || config->sectors_per_update > CD_READ_SECTORS_PER_UPDATE_MAX ||
	    config->copy_level > 15 || config->copy > CD_READ_COPY_CPU || cd_read_busy()) {
		return CD_READ_ERROR_ARGUMENT;
	}
	if (config->copy != _config.copy) {
		// What a take costs is measured again: the other copy's says nothing of this one's.
		memset(_e.cost, 0, sizeof(_e.cost));
	}
	_config = *config;
	_e.budget = _config.sectors_per_update;
	return CD_READ_OK;
}

// The lead-out from the drive's TOC, read again only once the disc may be another. Only with the drive free: Get TOC
// gives its words through the data port, where a queued read's sectors come. A TOC that can't be read, or one with no
// lead-out past the pregap, leaves it unknown, and no read is refused for it.
static void
_lead_out_ask(void)
{
	const uint32_t mark = __cd_block_disc_mark_any_get();

	if (mark != 0 && mark == _lead_out_mark) {
		return;
	}
	_lead_out = 0;
	_lead_out_mark = 0;

	cd_block_toc_t toc;

	if (cd_block_toc_get(&toc) != 0) {
		// The transfer may have been asked for and its DRDY not come.
		(void)cd_block_cmd_data_transfer_end();
		return;
	}

	const uint32_t entry = toc.entries[TOC_LEAD_OUT];

	if (entry != CD_BLOCK_TOC_ABSENT && (entry & TOC_FAD_MASK) > 150) {
		_lead_out = entry & TOC_FAD_MASK;
		_lead_out_mark = mark;
	}
}

void
__cd_read_disc_end_ask(void)
{
	if (!cd_read_busy()) {
		_lead_out_ask();
	}
}

int32_t
cd_read_start(cd_read_t *read)
{
	if (read == NULL || read->buffer == NULL || read->length == 0 || read->fad < 150 ||
	    _live(read)) {
		return CD_READ_ERROR_ARGUMENT;
	}
	// No buffer that touches the VDP1's frame buffer: the VDP1 swaps it at a change, and a read takes many frames, so its
	// bytes would be split between the two (#1120). Written so that no length wraps the sum.
	const uint32_t first = (uintptr_t)read->buffer & ~CPU_ADDRESS_PARTITION_MASK;

	if (first < VDP1_REGISTERS_FIRST && (first >= FRAME_BUFFER_FIRST || read->length > FRAME_BUFFER_FIRST - first)) {
		return CD_READ_ERROR_ARGUMENT;
	}

	const uint32_t ticks_1ms = cpu_frt_count_1ms_get();

	if (!cd_block_initialized() || ticks_1ms == 0) {
		return CD_READ_ERROR_STATE;
	}

	// What a blocking read had the drive read ahead (#1023) is let go here, where the wait for it holds no interrupt.
	__cd_block_ahead_end();

	// With reads queued the disc's end is the one the first of them was started with. While a sound plays the drive is
	// the stream's, and the start is refused below.
	if (!cd_read_busy() && (cd_block_read_hook_get() == NULL || cd_block_read_hook_get() == _hook)) {
		_lead_out_ask();
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	const cd_block_read_hook_t hook = cd_block_read_hook_get();

	if (hook != NULL && hook != _hook) {
		cpu_intc_mask_set(mask);
		return CD_READ_ERROR_STREAM;
	}

	// The drive stops at the lead-out and the sectors past it never come: the engine would ask for them again for ever
	// (#1179). In 64 bits, for no offset and length to wrap the sum.
	const uint64_t sectors = ((uint64_t)read->offset + read->length + SECTOR_SIZE - 1) / SECTOR_SIZE;

	if (_lead_out != 0 && read->fad + sectors > _lead_out) {
		cpu_intc_mask_set(mask);
		return CD_READ_ERROR_RANGE;
	}

	if (!cd_read_busy()) {
		_e.answer_ticks = _us_ticks(ANSWER_US, ticks_1ms);
		_e.answer_max_ticks = _us_ticks(ANSWER_MAX_US, ticks_1ms);
		_e.drive_ticks = _us_ticks(DRIVE_US, ticks_1ms);
		_e.quiet_ticks = _us_ticks(QUIET_US, ticks_1ms);
		_e.esel_ticks = _us_ticks(ESEL_US, ticks_1ms);
		_e.data_ticks = _us_ticks(DATA_US, ticks_1ms);
		_e.copy_first_ticks = _us_ticks(COPY_FIRST_US, ticks_1ms);
		_e.copy_max_ticks = _us_ticks(COPY_MAX_US, ticks_1ms);
		_e.slack_ticks = _us_ticks(FIELD_SLACK_US, ticks_1ms);
		_e.starved_ticks = _us_ticks(CD_READ_STARVED_US, ticks_1ms);
		_e.blank_guard_ticks = _us_ticks(BLANK_GUARD_US, ticks_1ms);
		_e.blank_take_ticks = _us_ticks(BLANK_TAKE_US, ticks_1ms);
		_e.held_ticks = _us_ticks(HELD_US, ticks_1ms);
		_e.arm_min_ticks = _arm_min_ticks();
		_e.field_ticks = _field_ticks();
		_e.budget = _config.sectors_per_update;
		cd_block_read_hook_set(_hook);
	}

	// Ended and not told: it's told no more, this start is what counts.
	(void)_untold(read);
	read->bytes = 0;
	read->error = 0;
	read->state = CD_READ_STATE_QUEUED;
	read->wait_at = _clock();
	read->passed = false;

	// The reads of a lower priority it goes before: the one under way, which holds it until it gives the drive up, and
	// those queued. A range is counted from the first read the one under way holds.
	read->held = _e.read != NULL && _e.read->state == CD_READ_STATE_READING &&
	    _e.read->priority < read->priority;
	if (read->held && !_higher_waits()) {
		_e.behind_from = _e.taken;
	}

	bool before = read->held;

	for (cd_read_t *other = _queue; other != NULL; other = other->next) {
		if (other->priority < read->priority) {
			other->passed = true;
			before = true;
		}
	}
	if (before) {
		_stats.before++;
	}
	_enqueue(read, false);

	if (_e.parked) {
		_arm(_e.arm_min_ticks);
	}

	cpu_intc_mask_set(mask);
	return CD_READ_OK;
}

void
cd_read_cancel(cd_read_t *read)
{
	if (read == NULL) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	if (_live(read)) {
		// One set aside is in the queue, though READING, and _end() takes it out. The one being read is out of it
		// already: the engine sees at its next command that what it holds was taken back. Its buffer is the program's
		// again once this returns, so a transfer into it goes elsewhere from here; and its struct is once it is told,
		// which may be before that command, so the engine holds _gone from here (#994).
		if (_e.read == read && _e.phase == PHASE_COPY && _e.words != _bounce) {
			_dma_aside();
		}
		_end(read, CD_READ_STATE_CANCELLED, 0);
		if (_e.read == read) {
			_e.read = &_gone;
			if (_e.parked) {
				_arm(_e.arm_min_ticks);
			}
		}
	}

	cpu_intc_mask_set(mask);
}

void
cd_read_release(cd_read_t *read)
{
	if (read == NULL) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	cd_read_cancel(read);
	(void)_untold(read);
	cpu_intc_mask_set(mask);
}

// Waits until the read has ended, or until fields of them have gone by, from left's count; 0, as long as it takes. The
// time is the engine's clock's and not the VDP2's: TVSTAT says V blank for as long as the display is off, which it may
// well be while a program loads.
static void
_live_wait(const cd_read_t *read, uint32_t fields, uint32_t *left)
{
	const uint32_t field_ticks = _field_ticks();
	const uint32_t field = (field_ticks != 0) ? field_ticks : _us_ticks(FIELD_DEFAULT_US, cpu_frt_count_1ms_get());
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	_e.blocked = true;
	if (_e.parked) {
		_arm(_e.arm_min_ticks);
	}

	uint32_t from = _clock();

	cpu_intc_mask_set(mask);

	while (_live(read) && (fields == 0 || *left != 0)) {
		// The clock is the ticks' too.
		cpu_intc_mask_set(15);
		const uint32_t now = _clock();
		cpu_intc_mask_set(mask);

		if (_keeper != NULL) {
			_keeper();
		}

		if (now - from >= field) {
			from += field;
			if (*left != 0) {
				(*left)--;
			}
		}
	}

	_e.blocked = false;
}

cd_read_state_t
cd_read_wait(cd_read_t *read, uint32_t fields)
{
	uint32_t left = fields;

	if (read == NULL) {
		return CD_READ_STATE_IDLE;
	}

	WATCH_SCOPE("cd_read_wait: a read");

	for (;;) {
		if (_live(read)) {
			_live_wait(read, fields, &left);
			cd_read_cancel(read);
		}

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		const bool untold = _untold(read);
		cpu_intc_mask_set(mask);

		if (untold && read->done != NULL) {
			read->done(read, read->work);
		}
		if (!_live(read)) {
			return read->state;
		}
		// Its done started it again: that one is waited for too, in what is left of the fields.
		if (fields != 0 && left == 0) {
			cd_read_release(read);
			return read->state;
		}
	}
}

void
cd_read_update(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	// Onto the ones being told: an update from a done adds its own after them.
	cd_read_t **tail = &_telling;

	while (*tail != NULL) {
		tail = &(*tail)->next;
	}
	*tail = _ended;
	_ended = NULL;

	// The frame that ends: its length, if the clock was carried through it, and the reads left waiting for a window.
	const uint32_t now = _clock();

	if (_e.carried) {
		_e.periods[_e.period_next] = now - _e.frame_at;
		_e.period_next = (_e.period_next + 1) % CD_READ_PERIODS;
	}
	_e.frame_at = now;
	if (_e.phase == PHASE_SLICE && _e.read != NULL) {
		_stats.slice_full++;
	}
	// No window has had room for a sector in all this time: one is taken now, with none. A sector that waits for a V
	// blank to go by (PHASE_BLANK) hasn't had room either: in a program whose idle starts less than a take before the
	// blank it is there at every update, and the window it was waiting in is closed by this one (#1207).
	if ((_e.phase == PHASE_SLICE || _e.phase == PHASE_BLANK) && _e.read != NULL && now - _e.fed_at >= _e.starved_ticks) {
		_e.starved = true;
	}
	_e.window = false;
	_e.budget = _config.sectors_per_update;

	if (cd_read_busy()) {
		_e.carried = _e.ticking;
		// A program that doesn't say where its idle begins has its window from here, before its frame's work: a
		// frame as long as the shortest of the last ones, whatever it waits for.
		if (!_e.idle_called) {
			_window_open(0, 0);
		}
		if (_e.parked) {
			_arm(_e.arm_min_ticks);
		}
	} else {
		_stop();
		if (cd_block_read_hook_get() == _hook && _keeper == NULL) {
			cd_block_read_hook_set(NULL);
		}
	}
	_e.idle_called = false;

	cpu_intc_mask_set(mask);

	// Told in the order they ended. A done may start a read again, this one or another, or one still to be told.
	while (_telling != NULL) {
		cd_read_t * const read = _telling;

		// A read that was let go of before it was told: a struct on the stack of a function that has returned, whose
		// state is what was written over it (cd_read_wait(), cd_read_release()).
		assert(read->state == CD_READ_STATE_DONE || read->state == CD_READ_STATE_CANCELLED ||
		    read->state == CD_READ_STATE_FAILED);

		_telling = read->next;
		read->next = NULL;
		if (read->done != NULL) {
			read->done(read, read->work);
		}
	}
}

void
cd_read_idle(void)
{
	// Before the mask: only the program's calls change the frames' lengths.
	uint32_t first = 0;
	const uint32_t field = cd_read_busy() ? _wait_field(&first) : 0;
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	(void)_clock();
	_e.idle_called = true;
	if (cd_read_busy()) {
		_window_open(field, first);
		if (_e.window && _e.parked) {
			_arm(_e.arm_min_ticks);
		}
	}

	cpu_intc_mask_set(mask);
}

bool
cd_read_busy(void)
{
	return (_queue != NULL) || (_e.read != NULL) || _e.sent || (_e.phase != PHASE_IDLE);
}

void
__cd_read_keeper_set(void (*keeper)(void))
{
	_keeper = keeper;
	if (keeper != NULL) {
		// The blocking reads are the queue's from now on, between two reads too.
		cd_block_read_hook_set(_hook);
	} else if (!cd_read_busy() && cd_block_read_hook_get() == _hook) {
		cd_block_read_hook_set(NULL);
	}
}

void
cd_read_stats_get(cd_read_stats_t *stats)
{
	if (stats == NULL) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	*stats = _stats;
	cpu_intc_mask_set(mask);
}
