/**
 *    Name:         m68k.c
 *    Description:  The $410 disc's 68000 program (cheviman/saturn-chevoz#202): one write or one read of an SCSP
 *                  register a command, so a machine that stops names the access.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "scsp_410.h"

// The SCSP's registers on the 68000's side (ST-077-R2 p. 4, Figure 1.3).
#define SCSP_REG(off)		(*(volatile uint16_t *)(0x100000UL + (off)))

void start(void) __attribute__((noreturn));

// From the reset vector (vectors.sx), the interrupt mask at 7 as the 68000 leaves reset, and never lowered.
void
start(void)
{
	volatile uint16_t * const mailbox = (volatile uint16_t *)S4_MAILBOX;
	uint16_t last = 0;

	mailbox[S4_M_ALIVE] = S4_ALIVE;
	for (;;) {
		const uint16_t command = mailbox[S4_M_COMMAND];

		if ((command == 0) || (command == last)) {
			continue;
		}
		last = command;

		const uint16_t reg = mailbox[S4_M_REG];

		if (mailbox[S4_M_OPERATION] == S4_WRITE) {
			SCSP_REG(reg) = mailbox[S4_M_VALUE];
		} else {
			mailbox[S4_M_RESULT] = SCSP_REG(reg);
		}
		mailbox[S4_M_ANSWER] = command;
	}
}
