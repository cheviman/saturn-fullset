/**
 *    Name:         m68k.c
 *    Description:  The SCSP readback disc's 68000 program (#291): one step at a time, as the SH-2 asks in the mailbox,
 *                  writes a register of scsp_readback.h with a pattern, reads it back and answers with what it read.
 *                  0.2.0: one step a command (0.1.0 ran every step in a row and hung on the console somewhere).
 *    Version:      0.2.0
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

static const uint16_t _regs[RB_REG_COUNT] = RB_REG_LIST;

// From the reset vector (vectors.sx), the stack pointer loaded and the status register's interrupt mask at 7, as the
// 68000 leaves reset: it is never lowered, so only a level 7 request could interrupt this, and scsp_readback.h's order
// never makes one.
void
start(void)
{
	volatile uint16_t * const mailbox = (volatile uint16_t *)RB_MAILBOX;
	uint16_t last = 0;

	// Every source disabled, every level 0, nothing pending: the same start as the SH-2's pass (main.c).
	SCSP_REG(RB_SCIEB) = 0;
	SCSP_REG(RB_SCILV0) = 0;
	SCSP_REG(RB_SCILV1) = 0;
	SCSP_REG(RB_SCILV2) = 0;
	SCSP_REG(RB_MCIEB) = 0;
	SCSP_REG(RB_SCIRE) = RB_RESET_ALL;
	SCSP_REG(RB_MCIRE) = RB_RESET_ALL;
	mailbox[RB_M_ALIVE] = RB_ALIVE;

	for (;;) {
		const uint16_t command = mailbox[RB_M_COMMAND];

		if ((command == 0) || (command == last) || (command > RB_STEP_COUNT)) {
			continue;
		}
		last = command;

		const uint16_t step = command - 1;
		const uint16_t reg = _regs[step / RB_PATTERN_COUNT];

		SCSP_REG(reg) = RB_PATTERN(reg, step % RB_PATTERN_COUNT);
		mailbox[RB_M_RESULT] = SCSP_REG(reg);
		mailbox[RB_M_ANSWER] = command;
	}
}
