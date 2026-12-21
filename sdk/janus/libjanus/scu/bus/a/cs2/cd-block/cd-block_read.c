/**
 *    Name:         cd-block_read.c
 *    Description:  Files read from the CD in the background while the game runs (#682): see cd-block/read.h. A queue of
 *                  reads, and the commands that take their sectors, sent from a tick of the FRT's compare B.
 *    Version:      0.2.0
 *    Created:      10-12-2026
 *    Modified:     21-12-2026 (0.2.0: a compare found passed once written is set again, stats.late, #715);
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
 *    Each phase is a command to send (or a flag to wait for) and what its answer means. A step with no command out runs
 *    the phase's action, which sends the same command however many times it's run: a refused command is sent again by
 *    running the action again. What changes the counts is done in the answers and the moves between phases.
 *
 *    A read's sectors make a sequence from its first (the one with offset's byte) to its last. requested, taken and
 *    buffered count them: asked of the drive, copied to the buffer, and in the partition at the last look. Only this
 *    code takes sectors out of the partition and no more come than were asked for, so the partition's count says which
 *    sector comes next (codec/stream.c reads its file the same way).
 */

#include <stddef.h>
#include <string.h>

#include <cd-block.h>
#include <cd-block/read.h>

#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>

#include "cd-block-internal.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_WORDS		(SECTOR_SIZE / 2)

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

// The status byte's code, under its flags (cd-block/cmd.h).
#define STATUS_CODE_MASK	0x0F

// The FRT's bits this writes (SH7604 Hardware Manual, section 11): TOCR's OCRS selects OCRB at the address OCRA and
// OCRB share. The bit cpu_frt_ocb_set() writes too.
#define TOCR_OCRS		0x10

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
// The least time a compare is set ahead, in ticks. //? How long the console takes from FRC's read to OCRB's write
// isn't measured. #715's first console run read 90 sectors a second with 2.35 commands a sector, where the frame's
// 6.8 ms free held about 5 takes of 1.07 ms; the native, with this at 2 and so every arm the program makes written
// late, reads 82 a second with 2.30. So _arm() sets a compare found late again, and stats.late counts how often.
#define ARM_MIN_TICKS		16
// The steps a tick runs at most before it lets the game run.
#define TICK_STEPS		8
// The times a refused command (status REJECT or WAIT) is sent, and the looks at the drive while it stops
// (codec/stream.c's HALT_TRIES, about 80 ms on the native).
#define COMMAND_TRIES		3
#define HALT_TRIES		200
// The steps a read through cd_block_sectors_read() runs before it takes the drive, to end a sector being taken: the
// spin cd_block_cmd_execute() allows a command.
#define YIELD_STEPS		0x00240000UL
// The engine's clock is FRC's 16 bits carried into 32 (_clock()), which holds only while FRC is read at least once a
// turn (65536 counts, 19.5 ms at phi/8 and 26.8 MHz): a parked timer ticks this far ahead, half a turn, and no step
// asks for more (DRIVE_US is the longest).
#define CLOCK_TICKS		0x8000
// A take's cost is the longest of the last ones: each new one that is shorter takes this part of it off.
#define COST_DECAY		8

// What a step asks for next: another at once, or nothing until cd_read_update() or cd_read_start().
#define STEP_NOW		0
#define STEP_PARK		UINT32_MAX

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
	// A sector taken (Get Then Delete Sector Data), its DRDY and copy, and the transfer ended.
	PHASE_GET,
	PHASE_DATA,
	PHASE_END,
	// The drive paused, then asked until it says it stopped; the partition is reset after.
	PHASE_HALT,
	PHASE_HALT_STATUS,
	// The drive asked whether it stopped, after QUIET_US with nothing come.
	PHASE_QUIET_STATUS,
	// No sector fits: the window is closed, its time or its sectors are all taken. Nothing until the next window.
	PHASE_SLICE
} phase_t;

static cd_read_config_t _config = CD_READ_CONFIG_DEFAULT;
static cd_read_stats_t _stats;

// The queue, its head the next to begin (the one read is _e.read, out of it), and the reads ended and not yet told.
static cd_read_t *_queue = NULL;
static cd_read_t *_ended = NULL;
// The ended reads cd_read_update() is telling, in order: a done that starts one of them again takes it out, as
// cd_read_start() takes a read out of _ended. Only the program's calls touch it, never a tick.
static cd_read_t *_telling = NULL;

static struct {
	phase_t phase;
	// A command sent and not answered, its tries, and the FRT ticks its answer has been awaited.
	bool sent;
	uint32_t tries;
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
	// The drive was left reading the range and nothing has taken it away.
	bool ours;
	// The partition wasn't as it was left: once reset, the sequence goes on from what was taken.
	bool again;
	// A sector's copy is done and its transfer to end; or it failed, with this status.
	bool copied;
	int32_t failing;
	// FRT ticks waited in the phase, since a sector last came, and when each was last added to.
	uint32_t waited;
	uint16_t waited_at;
	uint32_t quiet;
	uint16_t quiet_at;
	uint32_t halt_tries;
	// Sectors that may still be taken before the next update.
	uint32_t budget;
	// The timer's compare B is set, and parked (CLOCK_TICKS away, with nothing to do).
	bool ticking;
	bool parked;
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
	// The window: open until window_end, the next frame's start foretold, and the sectors begun in it.
	bool window;
	uint32_t window_end;
	uint32_t window_sectors;
	// A sector's take, from its Get Then Delete's send to its copy's end: the longest of the last ones (COST_DECAY),
	// 0 before the first; and when the one being taken was sent.
	uint32_t cost;
	uint32_t take_at;
	// The times, in ticks.
	uint32_t answer_ticks;
	uint32_t answer_max_ticks;
	uint32_t drive_ticks;
	uint32_t quiet_ticks;
	uint32_t esel_ticks;
	uint32_t data_ticks;
} _e = {
	.phase = PHASE_IDLE,
	.budget = CD_READ_SECTORS_PER_UPDATE_DEFAULT,
	.parked = true
};

// A sector only partly the read's, one that goes where the CPU can't write words, or one of a read taken back: its
// 2,048 bytes come here.
static uint16_t _bounce[SECTOR_WORDS] __aligned(4);

static int _hook(fad_t fad, void *output_buffer, uint32_t length);
static void _tick(void);

// ---------- The CD block ----------

static uint16_t
_hirq(void)
{
	return MEMORY_READ(16, CD_BLOCK(HIRQ));
}

// Clears the flags given: a write keeps the HIRQ bits written as 1 and clears those written as 0.
static void
_hirq_clear(uint16_t flags)
{
	MEMORY_WRITE(16, CD_BLOCK(HIRQ), (uint16_t)~flags);
}

// Sends a command and returns, as cd_block_cmd_execute() does before it waits: CMOK and the flags given cleared
// first (each command's, as cd-block_cmds.c gives them). False, and nothing sent, while the CD block is busy.
static bool
_send(uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4, uint16_t flags)
{
	if ((_hirq() & CMOK) == 0) {
		return false;
	}

	_hirq_clear(CMOK | flags);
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

	if (ticks < ARM_MIN_TICKS) {
		ticks = ARM_MIN_TICKS;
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

// Nothing to do until something asks: compare B set CLOCK_TICKS ahead. A tick can't turn its own interrupt off
// (cpu_frt.c's handler turns it back on after the tick), so a parked timer ticks every CLOCK_TICKS, finds nothing and
// carries the clock; cd_read_update() turns it off once nothing is queued.
static void
_park(void)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	const uint16_t at = (uint16_t)(cpu_frt_count_get() + CLOCK_TICKS);

	regs->tocr |= TOCR_OCRS;
	regs->ocrbh = (uint8_t)(at >> 8);
	regs->ocrbl = (uint8_t)(at & 0xFF);
	_e.parked = true;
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
// once a turn (CLOCK_TICKS).
static uint32_t
_clock(void)
{
	const uint16_t now = cpu_frt_count_get();

	_e.clock += (uint16_t)(now - _e.clock_at);
	_e.clock_at = now;
	return _e.clock;
}

// ---------- The window ----------

// The window opens until the next frame's start: this frame's update and the shortest of the last frames. Not before
// a frame has been measured, nor while the clock isn't carried since the update (the time to the end would be a guess).
static void
_window_open(void)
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
	_e.window_end = _e.frame_at + period;
	_e.window_sectors = 0;
	_stats.windows++;
}

// Whether a sector may be begun now: the window is open, the update's sectors aren't all taken, and the take ends
// before the window does by what the last ones cost. Before a take has been measured, one sector a window.
static bool
_fits(void)
{
	if (!_e.window || _e.budget == 0) {
		return false;
	}
	if (_e.cost == 0) {
		return _e.window_sectors == 0;
	}

	const int32_t left = (int32_t)(_e.window_end - _clock());

	return left >= (int32_t)_e.cost;
}

static uint32_t
_us_ticks(uint32_t us, uint32_t ticks_1ms)
{
	const uint32_t ticks = (us * ticks_1ms + 999) / 1000;

	return (ticks == 0) ? 1 : ticks;
}

// ---------- The queue ----------

static void
_unlink(cd_read_t **list, cd_read_t *read)
{
	for (cd_read_t **at = list; *at != NULL; at = &(*at)->next) {
		if (*at == read) {
			*at = read->next;
			read->next = NULL;
			return;
		}
	}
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

// The read has ended: out of the queue, if it was there, and into the ones to tell.
static void
_end(cd_read_t *read, cd_read_state_t state, int32_t error)
{
	_unlink(&_queue, read);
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

static bool
_stopped(uint8_t status)
{
	switch (status & STATUS_CODE_MASK) {
	case CD_STATUS_BUSY:
	case CD_STATUS_PLAY:
	case CD_STATUS_SEEK:
	case CD_STATUS_SCAN:
	case CD_STATUS_RETRY:
		return false;
	default:
		return true;
	}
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
	if (!_e.ours && _e.requested < _e.count && _range_left() == 0 && _e.buffered <= CD_READ_RANGE_LOW) {
		return _ask();
	}
	// The drive stopped before the range's end (another read took it, #682's yield), and is asked for the rest.
	if (!_e.ours && _range_left() != 0) {
		return _ask();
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
	_hirq_clear(DRDY);

	if (_e.failing != 0) {
		const int32_t status = _e.failing;

		_e.failing = 0;
		return _fail(status);
	}

	if (_e.copied) {
		_e.copied = false;
		_e.taken++;
		_e.buffered--;
		if (_e.budget != 0) {
			_e.budget--;
		}
		_e.quiet = 0;
		_stats.sectors++;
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

// Copies the sector the data port holds into its place: every word read out, as cd_block_transfer_data() does. A read
// taken back meanwhile has its sector read into the bounce and dropped: its buffer is the program's again.
static void
_copy(void)
{
	cd_read_t * const read = _e.read;
	const bool keep = (read->state == CD_READ_STATE_READING);
	const uint32_t head = (_e.taken == 0) ? _e.skip : 0;
	const uint32_t want = read->length - read->bytes;
	const uint32_t bytes = (SECTOR_SIZE - head < want) ? SECTOR_SIZE - head : want;
	uint8_t * const to = (uint8_t *)read->buffer + read->bytes;
	const bool direct = keep && (head == 0) && (bytes == SECTOR_SIZE) && (((uintptr_t)to & 1) == 0);
	uint16_t * const words = direct ? (uint16_t *)to : _bounce;

	// Interrupts above copy_level are taken during the copy, the one long piece of a tick.
	const uint8_t mask = cpu_intc_mask_get();

	if (_config.copy_level < mask) {
		cpu_intc_mask_set(_config.copy_level);
	}

	for (uint32_t i = 0; i < SECTOR_WORDS; i++) {
		words[i] = MEMORY_READ(16, CD_BLOCK(DTR));
	}

	cpu_intc_mask_set(mask);

	// The take's cost, from its command's send to here, the interrupts taken in the copy included: the longest of
	// the last ones.
	const uint32_t took = _clock() - _e.take_at;
	const uint32_t decayed = _e.cost - (_e.cost / COST_DECAY);

	_e.cost = (took > decayed) ? took : decayed;
	_stats.cost = _e.cost;

	if (keep) {
		if (!direct) {
			memcpy(to, (const uint8_t *)_bounce + head, bytes);
		}
		read->bytes += bytes;
	}
	_e.copied = true;
}

// The answer to the command sent, in _e.answer.
static uint32_t
_answered(void)
{
	const uint8_t status = (uint8_t)(_e.answer[0] >> 8);

	if ((status == CD_STATUS_REJECT) || ((status & CD_STATUS_WAIT) != 0)) {
		// Sent again by the phase's action, a few times.
		if (++_e.tries < COMMAND_TRIES) {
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
		if (_stopped(status) || ++_e.halt_tries >= HALT_TRIES) {
			_e.ours = false;
			_phase(PHASE_RESET);
			return STEP_NOW;
		}
		return _e.answer_ticks;

	case PHASE_QUIET_STATUS:
		if (_stopped(status)) {
			// It stopped with sectors of the range still to come: they are asked for again.
			_stats.resumed++;
			_e.ours = false;
			return _ask();
		}
		_e.quiet = 0;
		_phase(PHASE_DRIVE_WAIT);
		return _e.drive_ticks;

	default:
		return STEP_NOW;
	}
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
			return _ask();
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
			_e.requested = 0;
			_e.taken = 0;
			_e.buffered = 0;
			_e.ours = false;
			_e.again = false;
			_e.copied = false;
			_e.failing = 0;
			read->state = CD_READ_STATE_READING;
		}
		// The partition may hold what a read taken back left in it.
		_phase(PHASE_RESET);
		return STEP_NOW;

	case PHASE_RESET:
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
		return _ask();

	case PHASE_CONNECT:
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

	case PHASE_GET:
		// One sector for each command, the partition's oldest (#392). Its take is timed from here.
		if (_send(CMD_GET_DELETE << 8, 0, partition, 1, EHST | DRDY)) {
			_e.take_at = _clock();
			_e.window_sectors++;
		}
		return _e.answer_ticks;

	case PHASE_DATA:
		if ((_hirq() & DRDY) != 0) {
			_copy();
		} else if (_waited() < _e.data_ticks) {
			return _e.answer_ticks;
		} else {
			// The sector never came: the transfer is ended all the same, and the read fails.
			_e.failing = CD_READ_STATUS_TIMEOUT;
		}
		_phase(PHASE_END);
		return STEP_NOW;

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
		if (!_fits()) {
			return STEP_PARK;
		}
		_phase(PHASE_COUNT);
		return STEP_NOW;
	}
	return STEP_PARK;
}

// The FRT's compare B: a few steps, and the next tick set.
static void
_tick(void)
{
	const uint16_t from = cpu_frt_count_get();

	(void)_clock();
	_stats.ticks++;

	uint32_t next = STEP_NOW;

	for (uint32_t i = 0; i < TICK_STEPS && next == STEP_NOW; i++) {
		next = _step();
	}

	if (next == STEP_PARK) {
		_park();
	} else {
		_arm(next);
	}
	// A tick is far shorter than the FRT's turn (65536 counts, 19.5 ms at phi/8 in 320 mode): 16 bits hold it.
	_stats.frt += (uint16_t)(cpu_frt_count_get() - from);
}

// ---------- The other reads ----------

// cd_block_sector_read() and cd_block_sectors_read() while a read is queued: the sector being taken is ended, the
// drive stopped, the read made as those calls make it with no hook, and the drive given back (cd-block.h).
static int
_hook(fad_t fad, void *output_buffer, uint32_t length)
{
	_stop();

	// To a step with no command out, past any sector being taken.
	for (uint32_t i = 0; i < YIELD_STEPS; i++) {
		if (!_e.sent && _e.phase != PHASE_DATA && _e.phase != PHASE_END) {
			break;
		}
		(void)_step();
	}

	if (_e.ours && _range_left() != 0) {
		// Stopped, as the stream stops it (codec/stream.c's _drive_halt()).
		(void)cd_block_cdda_pause();

		for (uint32_t i = 0; i < HALT_TRIES; i++) {
			cd_block_status_t status;

			if (cd_block_cmd_status_get(&status) == 0 && _stopped(status.cd_status)) {
				break;
			}
		}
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
		_arm(ARM_MIN_TICKS);
	}
	return ret;
}

// ---------- The program's calls ----------

int32_t
cd_read_config_set(const cd_read_config_t *config)
{
	if (config == NULL ||
	    config->sectors_per_update == 0 || config->sectors_per_update > CD_READ_SECTORS_PER_UPDATE_MAX ||
	    config->copy_level > 15 || cd_read_busy()) {
		return CD_READ_ERROR_ARGUMENT;
	}
	_config = *config;
	_e.budget = _config.sectors_per_update;
	return CD_READ_OK;
}

int32_t
cd_read_start(cd_read_t *read)
{
	if (read == NULL || read->buffer == NULL || read->length == 0 || read->fad < 150 ||
	    read->state == CD_READ_STATE_QUEUED || read->state == CD_READ_STATE_READING) {
		return CD_READ_ERROR_ARGUMENT;
	}

	const uint32_t ticks_1ms = cpu_frt_count_1ms_get();

	if (!cd_block_initialized() || ticks_1ms == 0) {
		return CD_READ_ERROR_STATE;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	const cd_block_read_hook_t hook = cd_block_read_hook_get();

	if (hook != NULL && hook != _hook) {
		cpu_intc_mask_set(mask);
		return CD_READ_ERROR_STREAM;
	}

	if (!cd_read_busy()) {
		_e.answer_ticks = _us_ticks(ANSWER_US, ticks_1ms);
		_e.answer_max_ticks = _us_ticks(ANSWER_MAX_US, ticks_1ms);
		_e.drive_ticks = _us_ticks(DRIVE_US, ticks_1ms);
		_e.quiet_ticks = _us_ticks(QUIET_US, ticks_1ms);
		_e.esel_ticks = _us_ticks(ESEL_US, ticks_1ms);
		_e.data_ticks = _us_ticks(DATA_US, ticks_1ms);
		_e.budget = _config.sectors_per_update;
		cd_block_read_hook_set(_hook);
	}

	// Ended and not told: it's told no more, this start is what counts.
	_unlink(&_ended, read);
	_unlink(&_telling, read);
	read->bytes = 0;
	read->error = 0;
	read->state = CD_READ_STATE_QUEUED;
	_append(&_queue, read);

	if (_e.parked) {
		_arm(ARM_MIN_TICKS);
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

	if (read->state == CD_READ_STATE_QUEUED || read->state == CD_READ_STATE_READING) {
		// The one being read is out of the queue already: the engine sees its state at its next command.
		_end(read, CD_READ_STATE_CANCELLED, 0);
		if (_e.parked && _e.read == read) {
			_arm(ARM_MIN_TICKS);
		}
	}

	cpu_intc_mask_set(mask);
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
	_e.window = false;
	_e.budget = _config.sectors_per_update;

	if (cd_read_busy()) {
		_e.carried = _e.ticking;
		// A program that doesn't say where its idle begins has its window from here, before its frame's work.
		if (!_e.idle_called) {
			_window_open();
		}
		if (_e.parked) {
			_arm(ARM_MIN_TICKS);
		}
	} else {
		_stop();
		if (cd_block_read_hook_get() == _hook) {
			cd_block_read_hook_set(NULL);
		}
	}
	_e.idle_called = false;

	cpu_intc_mask_set(mask);

	// Told in the order they ended. A done may start a read again, this one or another, or one still to be told.
	while (_telling != NULL) {
		cd_read_t * const read = _telling;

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
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	(void)_clock();
	_e.idle_called = true;
	if (cd_read_busy()) {
		_window_open();
		if (_e.window && _e.parked) {
			_arm(ARM_MIN_TICKS);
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
