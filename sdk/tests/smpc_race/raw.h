/**
 *    Name:         raw.h
 *    Description:  nested.c's control's own raw path to the SMPC (#792): SF waited for at 0 and taken, for a caller that
 *                  writes its command after it, as Janus's smpc_smc_wait(true) did until #792, under a TAS.B lock of
 *                  its own (#806)
 *    Version:      0.2.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026 (0.2.0: its own lock, smpc_smc_claim is the library's own, #806)
 *    Author:       Sebastian Toyos
 *
 *    smpc_smc_wait(true) took SF through smpc_smc_claim and gave this CPU's interrupts back before it returned, so a
 *    handler of this CPU's that sent a command before the caller's COMREG write waited for good for an SF no command
 *    would clear (#779). It is no longer in Janus's API: a program sends through smpc_smc_send or smpc_smc_hold, which
 *    write the command under the take's mask. nested.c's control shows that hang, so it keeps the take here. The claim
 *    is the library's own since #806, so the take is under a lock of its own, TAS.B on a byte of work RAM through its
 *    cache-through address, as smpc_smc.c's (SH7604 hardware manual, 7.10, p. 202, and 8.4.4, p. 220).
 *    The lock is not Janus's: it keeps out neither Janus's VBLANK-IN handler nor the other CPU's sends. That suits
 *    nested.c, where only the master sends and its interrupts are masked for the take. It doesn't suit a sweep in
 *    which the master's handler sends while the slave takes: main.c's tail control sends with smpc_smc_send (with this
 *    take its slave disc had 19 commands written over each other, measured on the native).
 */

#ifndef _SMPC_RACE_RAW_H_
#define _SMPC_RACE_RAW_H_

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

// The controls' own lock: 0 when free, bit 7 set by the TAS.B that took it. In .bss, so 0 before main; reached only
// through its cache-through address, so neither CPU's cache keeps a copy.
static uint8_t _raw_lock;

#define RAW_LOCK	((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_raw_lock))

// T is 1 when the byte was 0: the lock is this CPU's.
static inline bool
_raw_lock_try(void)
{
	uint32_t taken;

	__asm__ volatile ("tas.b @%1\n"
	                  "\tmovt %0"
	    : "=r" (taken)
	    : "r" (RAW_LOCK)
	    : "t", "memory");

	return (taken != 0);
}

// SF read at 0, then taken: under the lock, with this CPU's interrupts masked for the take only and back as they were
// after it. The wait is unmasked and unlocked, as an INTBACK holds SF at 1 between its batches (ST-169-R1, p. 43) and
// its batches are taken by the SMPC's interrupt.
static inline void
raw_take(void)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);
	const uint8_t level = cpu_intc_mask_get();

	for (;;) {
		while ((*sf & SMPC_SMC_SF_BUSY) != 0) {
		}

		cpu_intc_mask_set(SMPC_SMC_MASK_ALL);

		bool free = false;

		if (_raw_lock_try()) {
			free = ((*sf & SMPC_SMC_SF_BUSY) == 0);

			if (free) {
				*sf = SMPC_SMC_SF_BUSY;
			}

			__asm__ volatile ("" : : : "memory");
			*RAW_LOCK = 0;
		}

		cpu_intc_mask_set(level);

		if (free) {
			return;
		}
	}
}

#endif /* !_SMPC_RACE_RAW_H_ */
