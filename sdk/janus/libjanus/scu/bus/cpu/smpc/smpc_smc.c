/**
 *    Name:         smpc_smc.c
 *    Description:  The SMPC's claim before a command, the same for both CPUs and for Janus's VBLANK-IN INTBACK (#745):
 *                  SF read at 0 and set to 1 with this CPU's interrupts masked and a TAS.B lock that keeps the other
 *                  CPU out; the hold of a command whose result is read, until it is read (#757); the parameters and
 *                  COMREG written under the take's mask (#779); and a failed CPU's lock given back (#778)
 *    Version:      0.5.0
 *    Created:      13-12-2026
 *    Modified:     29-12-2026 (0.5.0: __smpc_smc_stop_send, a stop's command, #1204)
 *                  24-12-2026 (0.4.1: the queue's two counts in one line of the cache, #1001)
 *                  21-12-2026 (0.4.0: smpc_smc_queue, a command sent just before the next INTBACK, #932)
 *                  13-12-2026
 *                  14-12-2026 (0.2.0: the hold until OREG31 is read; the lock waited for with interrupts on, #757)
 *                  14-12-2026 (0.3.0: smpc_smc_send, the hold writes the command too, #779)
 *                  14-12-2026 (0.3.1: smpc_smc_abandon, a failed CPU's lock given back, #778)
 *                  15-12-2026 (0.3.2: comment only: smpc_smc_wait no longer takes SF, #792)
 *                  15-12-2026 (0.3.3: smpc_smc_claim declared in smpc-internal.h, not in smpc/smc.h, #806)
 *    Author:       Sebastian Toyos
 *
 *    Why. A command is issued only once SF reads 0, and whoever issues it sets SF to 1 before the parameters and
 *    COMREG; with several issuers the program keeps any two from going out at once (ST-169-R1, 2.2, p. 13, and the
 *    command issue limitations, p. 19). Reading SF and writing it are two bus operations. #556 masked this CPU's
 *    interrupts between them, which keeps out the INTBACK Janus's VBLANK-IN handler sends on the master; the other
 *    CPU could still read SF at 0 in between and send its own command, and two commands went out over each other.
 *
 *    How. The SH-2's one read-modify-write the bus keeps whole is TAS.B: the bus is not released between its read
 *    and its write (SH7604 hardware manual, 7.10, p. 202), whoever asks for it, the other SH-2 included, and its read
 *    never comes from the cache (8.4.4, p. 220). It sets bit 7, and SF's busy flag is bit 0, so the lock is a byte of
 *    work RAM of its own, as libc/atomic/atomic.c's (#497): taken with TAS.B through its cache-through address
 *    (address | 0x20000000, table 7.3, p. 134), given back by writing 0. Each try is made with this CPU's interrupts
 *    masked to 15 (2.1.2, p. 16); a claim keeps the lock for the read of SF and the write, a few instructions.
 *    The VBLANK-IN handler takes the lock with one TAS.B and does not wait: when it is held, that field's INTBACK is
 *    skipped, as it is already skipped when SF reads 1. A handler of level 15 that spun on a lock held by the other
 *    CPU would hang the master if that CPU stopped holding it (its NMI can't be masked, 4.4.1, p. 72).
 *
 *    The hold (#757). The SMPC writes a command's code to OREG31 when it begins the command, and with SF that code
 *    says which command runs (SF 1) or has ended (SF 0) (ST-169-R1, the result parameters, p. 21); for every command
 *    smpc_smc_call sends, OREG31 is the whole result. Once SF reads 0 anything may take SF: this CPU's VBLANK-IN
 *    handler, or the other CPU, and a caller that read OREG31 after that read the other command's code. So a command
 *    whose result is read is held: smpc_smc_hold takes SF as a claim does and keeps the lock, with this CPU's
 *    interrupts as they were, until smpc_smc_release after the read. Meanwhile the VBLANK-IN handler's one try fails
 *    and its INTBACK waits for the next field, and the other CPU waits for the lock.
 *    A hold lasts the command's whole time, 30 us for most and over 100 ms for a clock change (ST-169-R1, each
 *    command's page), so a CPU that waits for the lock waits with its interrupts as they were, reading the byte with a
 *    plain read, and masks them for each try only.
 *    Which CPU holds the lock is written beside it (_smc_owner). A handler that interrupts a hold of its own CPU's and
 *    sends a command (an assert's or an exception's __reset, the master's NMI of a slave's crash) would wait for good
 *    for a lock its own CPU gives back only once the handler returns; it finds its own CPU there and sends its command
 *    under that hold, which still keeps the other CPU out, and leaves the lock as it was.
 *    //? Then the interrupted caller reads the handler's command's code: a command from a handler that interrupts one
 *    of its own CPU's has no right result for the interrupted one, as before #757.
 *
 *    The send (#779). Once SF is taken, nothing but the command clears it. A handler of this CPU's that ran between
 *    SF's take and the COMREG write, and sent a command, waited for SF to read 0 for good: it did since #556, as the
 *    take gave this CPU's interrupts back before the caller wrote COMREG. So smpc_smc_send and smpc_smc_hold write the
 *    parameters and COMREG themselves, before this CPU's interrupts are as they were again: a handler comes before
 *    the take, and its command goes out first, or after COMREG, and it waits for that command to end. The mask now
 *    lasts SF's take, at most the SMPC's 7 parameters (ST-169-R1, IREG0-IREG6, p. 6) and COMREG, a few more of the
 *    SMPC's bus cycles against a command's 30 us the hold waits unmasked. smpc_smc_claim is left to callers whose
 *    interrupts are masked through their COMREG write already, as Janus's VBLANK-IN handler's are at its level 15.
 *    smpc_smc_wait only waits since #792: it took SF too, for a caller that wrote after it, with this window.
 *
 *    A failed CPU (#778). A CPU that fails during a hold never reaches its release, and the other CPU's next command
 *    waits for the lock for good: the master's crash screen sends CDOFF and SSHOFF (__reset), so after a slave's
 *    failure in a hold the screen never came. smpc_smc_abandon gives the lock back for a CPU that won't send a command
 *    again: crash.c's slave calls it once it has asked for the master's NMI (the hold kept other commands from meeting
 *    that request until then). The command the lock was held for may still run: whoever takes SF next waits for it,
 *    as for any command.
 *    //? TAS.B between the two SH-2 of the console: the manual's statement above is all there is; atomic.c relies on
 *    the same one, and neither was measured on the console.
 *    //? crash.c's slave asks for the master's NMI without the claim, on purpose: it must not wait for an SMPC or a
 *    lock that never frees.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/intc.h>

#include <smpc/map.h>
#include <smpc/smc.h>

#include "smpc-internal.h"

// 0 when free, bit 7 set by the TAS.B that took it. In .bss, so it is 0 before main (__sys_init clears .bss before
// the slave can start); reached only through its cache-through address, so neither CPU's cache keeps a copy.
static uint8_t _smc_lock;

// The CPU that holds the lock, 1 plus its cpu_which_t, SMC_OWNER_NONE when none: written by the holder after its
// TAS.B and cleared before the lock is given back, so a CPU reads its own value here only while it holds the lock.
static uint8_t _smc_owner;

#define SMC_LOCK		((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_smc_lock))
#define SMC_OWNER		((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_smc_owner))

#define SMC_OWNER_NONE		0

typedef enum {
	// This try took the lock.
	SMC_LOCK_TAKEN,
	// This CPU held it already: the try is made from a handler that interrupted its hold.
	SMC_LOCK_OURS,
	// The other CPU holds it.
	SMC_LOCK_BUSY
} smc_lock_t;

static inline uint8_t __always_inline
_self(void)
{
	return (uint8_t)(cpu_dual_executor_get() + 1);
}

// T is 1 when the byte was 0: the lock is this CPU's.
static inline bool __always_inline
_lock_try(void)
{
	uint32_t taken;

	__asm__ volatile ("tas.b @%1\n"
	                  "\tmovt %0"
	    : "=r" (taken)
	    : "r" (SMC_LOCK)
	    : "t", "memory");

	return (taken != 0);
}

// One try, this CPU's interrupts masked by the caller. The owner is read only after a TAS.B that found the lock
// taken: the other CPU's holder may not have written its own value yet, but this CPU's value is there only while
// this CPU holds it.
static inline smc_lock_t __always_inline
_lock_take(uint8_t self)
{
	if (_lock_try()) {
		*SMC_OWNER = self;

		return SMC_LOCK_TAKEN;
	}

	return (*SMC_OWNER == self) ? SMC_LOCK_OURS : SMC_LOCK_BUSY;
}

// This CPU's interrupts masked by the caller: a handler of this CPU's that ran between the two writes would find the
// lock taken by no one it knows and wait for good. The owner goes first, so this CPU's value is never left beside a
// lock the other CPU takes next. Both are cache-through and the CPU writes in order: SF's write before them is out.
static inline void __always_inline
_lock_give(void)
{
	__asm__ volatile ("" : : : "memory");
	*SMC_OWNER = SMC_OWNER_NONE;
	*SMC_LOCK = 0;
}

// The other CPU holds the lock: waited for with a plain read and this CPU's interrupts as they are, as a hold lasts
// a whole command, so the other CPU's TAS.B doesn't lock the bus at each turn.
static inline void __always_inline
_lock_wait(void)
{
	while (*SMC_LOCK != 0) {
	}
}

// SF read at 0 and set to 1, under the lock and with this CPU's interrupts masked.
static inline bool __always_inline
_sf_take(void)
{
	volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);

	const bool free = ((*reg_sf & SMPC_SMC_SF_BUSY) == 0);

	if (free) {
		*reg_sf = SMPC_SMC_SF_BUSY;
	}

	return free;
}

bool
smpc_smc_claim(bool spin)
{
	const uint8_t self = _self();
	const uint8_t level = cpu_intc_mask_get();

	for (;;) {
		cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

		const smc_lock_t lock = _lock_take(self);

		// One try (the VBLANK-IN handler's) gives up on a hold of its own CPU's too: the code it interrupted has yet to
		// read its command's result.
		if ((lock == SMC_LOCK_TAKEN) || ((lock == SMC_LOCK_OURS) && spin)) {
			const bool free = _sf_take();

			if (lock == SMC_LOCK_TAKEN) {
				_lock_give();
			}

			cpu_intc_mask_set(level);

			return free;
		}

		cpu_intc_mask_set(level);

		if (!spin) {
			return false;
		}

		_lock_wait();
	}
}

// The parameters, then the command (ST-169-R1, 2.2, p. 13), with SF taken and this CPU's interrupts masked by the
// caller. IREG0 is also how the program answers an INTBACK between its batches (p. 50), so none goes out before SF
// is the caller's.
static inline void __always_inline
_issue(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count)
{
	for (uint32_t i = 0; i < ireg_count; i++) {
		MEMORY_WRITE(8, IREG(i), iregs[i]);
	}

	MEMORY_WRITE(8, SMPC(COMREG), command);
}

// SF waited for at 0, then taken under the lock and the command written, these with this CPU's interrupts masked
// (#779). keep: the lock stays after COMREG, for the caller to read the result (a hold), or goes back at once (a
// send). Returns true when this call took the lock and kept it.
static inline bool __always_inline
_take_issue(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count, bool keep)
{
	volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);
	const uint8_t self = _self();
	const uint8_t level = cpu_intc_mask_get();

	for (;;) {
		// A command running holds SF at 1, an INTBACK between its batches too (ST-169-R1, p. 43), and its batches
		// are taken by the SMPC's interrupt: waited for with this CPU's interrupts as they are.
		while ((*reg_sf & SMPC_SMC_SF_BUSY) != 0) {
		}

		cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

		const smc_lock_t lock = _lock_take(self);

		if (lock == SMC_LOCK_BUSY) {
			cpu_intc_mask_set(level);
			_lock_wait();

			continue;
		}

		const bool free = _sf_take();

		if (free) {
			_issue(command, iregs, ireg_count);
		}

		// Kept only by the call that took it: a hold this CPU was in already, interrupted by this call, keeps it.
		const bool held = (free && keep && (lock == SMC_LOCK_TAKEN));

		if ((lock == SMC_LOCK_TAKEN) && !held) {
			_lock_give();
		}

		cpu_intc_mask_set(level);

		if (free) {
			return held;
		}

		// SF was taken between the wait and the lock: by this CPU's VBLANK-IN handler, or by the other CPU before
		// this try took the lock.
	}
}

void
smpc_smc_send(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count)
{
	// Before anything is taken: an assert's screen sends commands too.
	assert(ireg_count <= SMPC_SMC_IREG_COUNT);

	(void)_take_issue(command, iregs, ireg_count, false);
}

bool
smpc_smc_hold(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count)
{
	assert(ireg_count <= SMPC_SMC_IREG_COUNT);

	return _take_issue(command, iregs, ireg_count, true);
}

void
smpc_smc_release(bool held)
{
	if (!held) {
		return;
	}

	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(SMPC_SMC_MASK_ALL);
	_lock_give();
	cpu_intc_mask_set(level);
}

void
smpc_smc_abandon(void)
{
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

	// This CPU's value is beside the lock only while this CPU holds it (_smc_owner): whatever hold took it, nested
	// or not, none of them will give it back.
	if (*SMC_OWNER == _self()) {
		_lock_give();
	}

	cpu_intc_mask_set(level);
}

/* IREG0's break request: the INTBACK that has data left ends there (ST-169-R1 p. 50, figure 3.4) */
#define SMC_IREG0_BREAK		0x40U
/* SF's reads a stop waits through, at most: each is a read of the SMPC's bus, so this is far over the 320 ms the
 * longest command takes (ST-169-R1 p. 35). Only an SMPC that doesn't answer runs it out. */
#define SMC_STOP_PASSES		0x100000UL
/* The break is written once in this many reads: the SMPC may not be at a batch's end yet when the first one goes */
#define SMC_STOP_BREAK_EVERY	0x100UL

static void
_stop_wait(void)
{
	volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);

	for (uint32_t pass = 1; (pass <= SMC_STOP_PASSES) && ((*reg_sf & SMPC_SMC_SF_BUSY) != 0); pass++) {
		if ((pass % SMC_STOP_BREAK_EVERY) == 0) {
			MEMORY_WRITE(8, IREG(0), SMC_IREG0_BREAK);
		}
	}
}

void
__smpc_smc_stop_send(cpu_smpc_cmd_t command)
{
	_stop_wait();

	// The other CPU may be between its take of SF and its COMREG: waited for, with a limit, as it may have died there.
	// This CPU's own hold is never returned to.
	for (uint32_t pass = 0; (pass < SMC_STOP_PASSES) && !_lock_try() && (*SMC_OWNER != _self()); pass++) {
	}

	_stop_wait();

	*(volatile uint8_t *)SMPC(SF) = SMPC_SMC_SF_BUSY;
	_issue(command, NULL, 0);
	_stop_wait();
	_lock_give();
}

/* The commands waiting for a VBLANK-IN (smpc_smc_queue, #932). The writer's count and the handler's are each written by
 * one side, the writer's with the handler held off, as two of this CPU's levels may queue. */
static smpc_smc_queue_entry_t _queue_own[SMPC_SMC_QUEUE_COUNT];
// Changed only with nothing waiting (smpc_smc_queue_config_set)
static smpc_smc_queue_entry_t *_queue = _queue_own;
static uint32_t _queue_room = SMPC_SMC_QUEUE_COUNT;
static bool _queue_all = false;
// In one line of the cache, as every VBLANK-IN reads both (#1001): _queue_counts[0] of them queued, [1] sent
static volatile uint32_t _queue_counts[2] __aligned(8);
#define _queued		(_queue_counts[0])
#define _queue_sent	(_queue_counts[1])

/* How long the VBLANK-IN's handler waits for the command it sent to end. Every command but the clock changes, the
 * system reset and INTBACK takes 30 to 70 us at most (ST-169-R1, tables 2.1 to 2.3, pp. 11 and 12); one that takes
 * longer costs its field's INTBACK, which finds SF at 1 and isn't sent. */
#define SMC_QUEUE_WAIT_US	100U
#define US_PER_MS		1000U

bool
smpc_smc_queue_config_set(const smpc_smc_queue_config_t *config)
{
	assert(config != NULL);
	assert((config->entries == NULL) || (config->count > 0));

	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

	const bool empty = (_queued == _queue_sent);

	if (empty) {
		_queue = (config->entries != NULL) ? config->entries : _queue_own;
		_queue_room = (config->entries != NULL) ? config->count : SMPC_SMC_QUEUE_COUNT;
		_queue_all = config->all;
	}

	cpu_intc_mask_set(level);

	return empty;
}

bool
smpc_smc_queue(cpu_smpc_cmd_t command, const uint8_t *iregs, uint32_t ireg_count)
{
	assert(ireg_count <= SMPC_SMC_IREG_COUNT);

	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

	const bool room = ((_queued - _queue_sent) < _queue_room);

	if (room) {
		smpc_smc_queue_entry_t * const entry = &_queue[_queued % _queue_room];

		entry->command = command;
		entry->ireg_count = (uint8_t)ireg_count;

		for (uint32_t i = 0; i < ireg_count; i++) {
			entry->iregs[i] = iregs[i];
		}

		_queued++;
	}

	cpu_intc_mask_set(level);

	return room;
}

bool
__smpc_smc_queued(void)
{
	return (_queued != _queue_sent);
}

// The oldest command that waits, and whether it went.
static bool
_queue_one_send(void)
{
	// One try, as the INTBACK's own: this handler can't wait for the other CPU nor for a command in progress.
	if (!smpc_smc_claim(false)) {
		return false;
	}

	const smpc_smc_queue_entry_t * const entry = &_queue[_queue_sent % _queue_room];

	_issue(entry->command, entry->iregs, entry->ireg_count);
	_queue_sent++;

	/* 0 with the FRT on an external clock: no wait then, and the INTBACK goes out a field later. */
	const uint32_t wait = (cpu_frt_count_1ms_get() * SMC_QUEUE_WAIT_US) / US_PER_MS;
	const uint16_t start = cpu_frt_count_get();

	while (((*(volatile uint8_t *)SMPC(SF) & SMPC_SMC_SF_BUSY) != 0) &&
	    ((uint16_t)(cpu_frt_count_get() - start) < wait)) {
	}

	return true;
}

void
__smpc_smc_queue_send(void)
{
	// With all, one that takes longer than the wait leaves SF at 1, and the next one's try ends this field's.
	while ((_queued != _queue_sent) && _queue_one_send() && _queue_all) {
	}
}
