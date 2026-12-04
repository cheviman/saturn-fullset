/**
 *    Name:         m68k.c
 *    Description:  The SCSP readback disc's 68000 program (#291): writes each register of scsp_readback.h with its two
 *                  patterns, reads it back after each, and leaves what it read in the mailbox for the SH-2.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "scsp_readback.h"

// The SCSP's registers on the 68000's side (ST-077-R2 p. 4, Figure 1.3; sdk/sound/slot.h's SCSP_REG_BASE).
#define SCSP_REG_BASE		0x100000UL
#define SCSP_REG(off)		(*(volatile uint16_t *)(SCSP_REG_BASE + (off)))

void start(void) __attribute__((noreturn));

// From the reset vector (vectors.sx), the stack pointer loaded and the status register's interrupt mask at 7, as the
// 68000 leaves reset: it is never lowered, so only a level 7 request could interrupt this, and scsp_readback.h's order
// never makes one.
void
start(void)
{
	volatile uint16_t * const mailbox = (volatile uint16_t *)RB_MAILBOX;

	mailbox[RB_M_STEP] = RB_STEP_NONE;
	mailbox[RB_M_ALIVE] = RB_ALIVE;

	// Every source disabled, every level 0, nothing pending: the same start as the SH-2's pass (main.c).
	SCSP_REG(RB_SCIEB) = 0;
	SCSP_REG(RB_SCILV0) = 0;
	SCSP_REG(RB_SCILV1) = 0;
	SCSP_REG(RB_SCILV2) = 0;
	SCSP_REG(RB_MCIEB) = 0;
	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;

	for (uint16_t i = 0; i < RB_REG_COUNT; i++) {
		const uint16_t reg = RB_REG(i);

		for (uint16_t p = 0; p < RB_PATTERN_COUNT; p++) {
			mailbox[RB_M_STEP] = i * RB_PATTERN_COUNT + p;
			SCSP_REG(reg) = RB_PATTERN(reg, p);
			mailbox[RB_M_RESULTS + i * RB_PATTERN_COUNT + p] = SCSP_REG(reg);
		}
	}

	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;
	mailbox[RB_M_STEP] = RB_STEP_DONE;

	for (;;) {
	}
}
