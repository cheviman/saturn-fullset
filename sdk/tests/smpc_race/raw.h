/**
 *    Name:         raw.h
 *    Description:  The controls' own raw path to the SMPC (#792): SF waited for at 0 and taken, for a caller that
 *                  writes its command after it, as Janus's smpc_smc_wait(true) did until #792
 *    Version:      0.1.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026
 *    Author:       Sebastian Toyos
 *
 *    smpc_smc_wait(true) took SF through smpc_smc_claim and gave this CPU's interrupts back before it returned, so a
 *    handler of this CPU's that sent a command before the caller's COMREG write waited for good for an SF no command
 *    would clear (#779). It is no longer in Janus's API: a program sends through smpc_smc_send or smpc_smc_hold, which
 *    write the command under the take's mask. The controls of smpc_race show what the fixes fixed, so they keep it
 *    here, built on the claim as it was.
 */

#ifndef _SMPC_RACE_RAW_H_
#define _SMPC_RACE_RAW_H_

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

// SF read at 0, then taken through the claim (the lock kept for the take only, this CPU's interrupts back as they
// were): the wait is unmasked and unlocked, as an INTBACK holds SF at 1 between its batches (ST-169-R1, p. 43) and
// its batches are taken by the SMPC's interrupt.
static inline void
raw_take(void)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	for (;;) {
		while ((*sf & SMPC_SMC_SF_BUSY) != 0) {
		}

		if (smpc_smc_claim(true)) {
			return;
		}
	}
}

#endif /* !_SMPC_RACE_RAW_H_ */
