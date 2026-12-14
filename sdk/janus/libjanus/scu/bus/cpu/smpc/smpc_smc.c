/**
 *    Name:         smpc_smc.c
 *    Description:  The SMPC's claim before a command, the same for both CPUs and for Janus's VBLANK-IN INTBACK (#745):
 *                  SF read at 0 and set to 1 with this CPU's interrupts masked and a TAS.B lock that keeps the other
 *                  CPU out; and the hold of a command whose result is read, the lock kept until it is read (#757)
 *    Version:      0.2.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *                  14-12-2026 (0.2.0: the hold until OREG31 is read; the lock waited for with interrupts on, #757)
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
 *    of its own CPU's has no right result for the interrupted one, as before #757. A handler that lands between SF's
 *    take and the COMREG write waits for good for an SF no command will clear, as it did before #757 too.
 *    //? A slave that crashes during a hold leaves the lock taken, and the master's __reset, which sends CDOFF and
 *    SSHOFF, waits for it for good. Before #757 the slave kept the lock for a few masked instructions only.
 *    //? TAS.B between the two SH-2 of the console: the manual's statement above is all there is; atomic.c relies on
 *    the same one, and neither was measured on the console.
 *    //? crash.c's slave asks for the master's NMI without the claim, on purpose: it must not wait for an SMPC or a
 *    lock that never frees.
 */

#include <stdbool.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>

#include <smpc/map.h>
#include <smpc/smc.h>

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

bool
smpc_smc_hold(void)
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

		if (_sf_take()) {
			cpu_intc_mask_set(level);

			return (lock == SMC_LOCK_TAKEN);
		}

		// SF was taken between the wait and the lock: by this CPU's VBLANK-IN handler, or by the other CPU before
		// this try took the lock.
		if (lock == SMC_LOCK_TAKEN) {
			_lock_give();
		}

		cpu_intc_mask_set(level);
	}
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
