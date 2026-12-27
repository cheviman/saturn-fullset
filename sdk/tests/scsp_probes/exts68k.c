/**
 *    Name:         exts68k.c
 *    Description:  The sound probes' 68000 program for EXTS (cheviman/saturn-chevoz#340): the least and the most of
 *                  SP_EXTS_READS reads of $EE0 and $EE2, and of a slot register that holds a known word. The SH-2
 *                  runs it with the CD silent and with it playing.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "slot.h"
#include "scsp_probes.h"

void start(void) __attribute__((noreturn));

#define RESULT(w)		(*(volatile uint16_t *)(uintptr_t)(SP_RESULTS + 2 * (uint32_t)(w)))
#define EXTS0			0xEE0

void
start(void)
{
	// Signed: a sample's least and most.
	static const uint16_t regs[3] = { EXTS0, EXTS0 + 2, SP_EXTS_CONTROL_REG };

	RESULT(SP_W_MAGIC) = SP_EXTS_MAGIC;
	SCSP_REG(SP_EXTS_CONTROL_REG) = SP_EXTS_CONTROL;
	for (uint16_t r = 0; r < 3; r++) {
		volatile uint16_t * const at = &SCSP_REG(regs[r]);
		int16_t least = 32767;
		int16_t most = -32768;

		for (uint16_t i = 0; i < SP_EXTS_READS; i++) {
			const int16_t v = (int16_t)*at;

			if (v < least)
				least = v;
			if (v > most)
				most = v;
		}
		RESULT(SP_W_EXTS(2 * r)) = (uint16_t)least;
		RESULT(SP_W_EXTS(2 * r + 1)) = (uint16_t)most;
	}
	RESULT(SP_W_STATE) = SP_STATE_DONE;

	for (;;) {
	}
}
