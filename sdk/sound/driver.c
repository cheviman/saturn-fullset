/**
 *    Name:         driver.c
 *    Description:  Janus's 68000 sound driver: the program the SCSP's 68EC000 runs from sound RAM. It
 *                  keys off the SCSP's slots and cuts them from the outputs, then executes the commands the SH-2's sound API puts
 *                  in the mailbox (scsp/sound.h) until the power is cut.
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdbool.h>

#include "slot.h"
#include <scsp/sound.h>

void start(void) __attribute__((noreturn));

/* The link script's .bss bounds (sdk/cmake/m68k-sound-ram.ld). */
extern char __bss_start[];
extern char __bss_end[];

/* The mailbox: the 68000's side of the sound RAM, where the SH-2's sound API and this driver meet
 * (scsp/sound.h). Reached by the symbol vectors.sx exports at its first byte, not by the number: GCC
 * takes a constant pointer below 4 KB for an offset from NULL and refuses the access
 * (-Werror=array-bounds, "source object is likely at address zero"). */
extern volatile uint16_t mailbox[];

/* The shadow: the last word written to each slot's SCSP_SLOT_CONTROL without KYONEX (ST-077-R2 p. 35).
 * A key on while the slot is already on is ignored (p. 35), so a playing slot is keyed off before it is
 * keyed on again: the shadow holds the bits that must survive the key off. */
static uint16_t shadow[SCSP_SLOT_COUNT];

/* The last word written to each slot's SCSP_SLOT_DIRECT: its high byte (DISDL, DIPAN) is the slot's own sound,
 * its low byte (EFSDL, EFPAN) the level of the EFREG or the external input of the slot's number (ST-077-R2 p.
 * 86-87), so a command that sets one half writes the other half as it was (#108: the CD's audio goes through
 * slots 16 and 17's low byte, which PLAY and LEVEL on those slots must not clear). */
static uint16_t direct[SCSP_SLOT_COUNT];

/* Write the slot's SCSP_SLOT_DIRECT with the half in mask from value and the other half as it was. */
static void
direct_set(uint16_t slot, uint16_t mask, uint16_t value)
{
	direct[slot] = (direct[slot] & ~mask) | (value & mask);
	SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = direct[slot];
}

/* Execute one entry of the queue (scsp/sound.h): true if it was executed, false if it was refused. */
static bool
execute(const volatile uint16_t *entry)
{
	const uint16_t op = entry[SCSP_SOUND_E_OP / 2];
	const uint16_t slot = entry[SCSP_SOUND_E_SLOT / 2];

	/* A slot of SCSP_SLOT_COUNT or more, or an unknown opcode, is refused: nothing is written. */
	if (slot >= SCSP_SLOT_COUNT)
		return false;

	switch (op) {
	case SCSP_SOUND_OP_PLAY: {
		const uint16_t flags = entry[SCSP_SOUND_E_FLAGS / 2];

		/* Key the slot off first if it plays (ST-077-R2 p. 35: a key on while the slot is already on is
		 * ignored). */
		if (shadow[slot] & SCSP_KYONB) {
			shadow[slot] &= ~SCSP_KYONB;
			SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
			SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
		}

		/* The slot's registers, and its control word last: the key on starts the slot from what they hold
		 * then (ST-077-R2 p. 25, Figure 4.2, for the words). */
		SCSP_SLOT_REG(slot, SCSP_SLOT_SA_LO) = entry[SCSP_SOUND_E_SA_LO / 2];
		SCSP_SLOT_REG(slot, SCSP_SLOT_LSA) = entry[SCSP_SOUND_E_LSA / 2];
		SCSP_SLOT_REG(slot, SCSP_SLOT_LEA) = entry[SCSP_SOUND_E_LEA / 2];
		SCSP_SLOT_REG(slot, SCSP_SLOT_EG_ATTACK) = SCSP_EG_FASTEST & SCSP_AR_MASK;
		SCSP_SLOT_REG(slot, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST & SCSP_RR_MASK;
		SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = entry[SCSP_SOUND_E_LEVEL / 2] & SCSP_TL_MASK;
		SCSP_SLOT_REG(slot, SCSP_SLOT_MOD) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_LFO) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_PITCH) = ((entry[SCSP_SOUND_E_OCT / 2] & SCSP_OCT_MASK) << SCSP_OCT_SHIFT)
			| (entry[SCSP_SOUND_E_FNS / 2] & SCSP_FNS_MASK);
		direct_set(slot, SCSP_DIRECT_SLOT_MASK, (SCSP_DISDL_FULL << SCSP_DISDL_SHIFT)
			| ((entry[SCSP_SOUND_E_PAN / 2] & SCSP_DIPAN_MASK) << SCSP_DIPAN_SHIFT));

		/* The control word: KYONB, LPCTL, PCM8B, and the sample's high bits (ST-077-R2 p. 35-38). */
		uint16_t lpctl = (flags & SCSP_SOUND_F_LOOP) ? SCSP_LPCTL_NORMAL : SCSP_LPCTL_OFF;
		shadow[slot] = SCSP_KYONB
			| (lpctl << SCSP_LPCTL_SHIFT)
			| ((flags & SCSP_SOUND_F_PCM8B) ? SCSP_PCM8B : 0)
			| (entry[SCSP_SOUND_E_SA_HI / 2] & SCSP_SA_HI_MASK);
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
		return true;
	}

	case SCSP_SOUND_OP_STOP:
		/* Key the slot off: its envelope releases (ST-077-R2 p. 35, Table 4.10). */
		shadow[slot] &= ~SCSP_KYONB;
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
		return true;

	case SCSP_SOUND_OP_LEVEL:
		/* The slot's TL and DIPAN, while it plays or not (ST-077-R2 p. 72, 86). */
		SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = entry[SCSP_SOUND_E_LEVEL / 2] & SCSP_TL_MASK;
		direct_set(slot, SCSP_DIRECT_SLOT_MASK, (SCSP_DISDL_FULL << SCSP_DISDL_SHIFT)
			| ((entry[SCSP_SOUND_E_PAN / 2] & SCSP_DIPAN_MASK) << SCSP_DIPAN_SHIFT));
		return true;

	case SCSP_SOUND_OP_EFFECT:
		/* The slot's EFSDL and EFPAN: the level of its EFREG or external input to the DAC, and where it goes
		 * (ST-077-R2 p. 86-87, Tables 4.29 and 4.30); the slot's own DISDL and DIPAN as they were (#108). */
		direct_set(slot, SCSP_DIRECT_EFFECT_MASK, ((entry[SCSP_SOUND_E_LEVEL / 2] & SCSP_EFSDL_MASK) << SCSP_EFSDL_SHIFT)
			| (entry[SCSP_SOUND_E_PAN / 2] & SCSP_EFPAN_MASK));
		return true;

	default:
		return false;
	}
}

/* The 68000 comes here from its reset vector (vectors.sx), with the stack pointer already loaded from
 * vector 0: C needs nothing else set up. */
void
start(void)
{
	/* Clear .bss, byte by byte: the stack is in .data (vectors.sx), so .bss is all the driver's own. */
	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;

	/* SCSP set-up: key off every slot, then no slot reaches the DAC or the DSP (ST-077-R2 p. 35, 86). */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = 0;
	}
	/* Key off every slot: KYONEX keys on or off by each slot's KYONB (ST-077-R2 p. 35). */
	SCSP_SLOT_REG(0, SCSP_SLOT_CONTROL) = SCSP_KYONEX;

	/* The DSP's program is already cleared: the SH-2 does it before it copies this driver, since the DSP
	 * writes into sound RAM while the 68000 is stopped (scsp_sound_init()). */

	/* The shadows are all 0: no slot is keyed on, none reaches the DAC, and neither does the CD's audio. */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		shadow[slot] = 0;
		direct[slot] = 0;
	}

	/* Tell the SH-2 the driver is ready (scsp/sound.h). */
	mailbox[SCSP_SOUND_MB_READY / 2] = SCSP_SOUND_READY;

	uint16_t tail = 0;
	uint16_t done = 0;
	uint16_t refused = 0;

	for (;;) {
		uint16_t head = mailbox[SCSP_SOUND_MB_HEAD / 2];
		/* A HEAD the SH-2 wrote at SCSP_SOUND_QUEUE_LENGTH or more is not trusted: reduce it modulo the
		 * length (scsp/sound.h). */
		head %= SCSP_SOUND_QUEUE_LENGTH;

		while (tail != head) {
			const volatile uint16_t *entry = &mailbox[(SCSP_SOUND_MB_QUEUE + tail * SCSP_SOUND_ENTRY_SIZE) / 2];
			bool executed = execute(entry);

			if (executed)
				done++;
			else
				refused++;

			/* Write the counter's mailbox word, and only then move TAIL on (scsp/sound.h). */
			if (executed)
				mailbox[SCSP_SOUND_MB_DONE / 2] = done;
			else
				mailbox[SCSP_SOUND_MB_REFUSED / 2] = refused;

			tail = (tail + 1) % SCSP_SOUND_QUEUE_LENGTH;
			mailbox[SCSP_SOUND_MB_TAIL / 2] = tail;
		}
	}
}
