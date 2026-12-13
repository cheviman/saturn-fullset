/**
 *    Name:         smpc_smc.c
 *    Description:  The SMPC's claim before a command, the same for both CPUs and for Janus's VBLANK-IN INTBACK (#745):
 *                  SF read at 0 and set to 1 with this CPU's interrupts masked and a TAS.B lock that keeps the other
 *                  CPU out
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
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
 *    (address | 0x20000000, table 7.3, p. 134), given back by writing 0. Its holder has its interrupts masked to 15
 *    (2.1.2, p. 16) and keeps it for the read of SF and the write, a few instructions, so the other CPU waits that
 *    long at most.
 *    The VBLANK-IN handler takes the lock with one TAS.B and does not wait: when the slave holds it, that field's
 *    INTBACK is skipped, as it is already skipped when SF reads 1. A handler of level 15 that spun on a lock held by
 *    the other CPU would hang the master if that CPU stopped holding it (its NMI can't be masked, 4.4.1, p. 72).
 *    //? TAS.B between the two SH-2 of the console: the manual's statement above is all there is; atomic.c relies on
 *    the same one, and neither was measured on the console.
 *    //? crash.c's slave asks for the master's NMI without the claim, on purpose: it must not wait for an SMPC or a
 *    lock that never frees.
 */

#include <stdbool.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

#include <smpc/map.h>
#include <smpc/smc.h>

// 0 when free, bit 7 set by the TAS.B that took it. In .bss, so it is 0 before main (__sys_init clears .bss before
// the slave can start); reached only through its cache-through address, so neither CPU's cache keeps a copy.
static uint8_t _smc_lock;

#define SMC_LOCK		((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_smc_lock))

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

bool
smpc_smc_claim(bool spin)
{
	volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

	bool locked = _lock_try();

	while (spin && !locked) {
		locked = _lock_try();
	}

	bool free = false;

	if (locked) {
		free = ((*reg_sf & SMPC_SMC_SF_BUSY) == 0);

		if (free) {
			*reg_sf = SMPC_SMC_SF_BUSY;
		}

		// SF's write is out before the lock is given back: the CPU writes in order, and both are cache-through.
		__asm__ volatile ("" : : : "memory");
		*SMC_LOCK = 0;
	}

	cpu_intc_mask_set(level);

	return free;
}
