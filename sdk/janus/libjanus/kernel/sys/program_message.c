/**
 *    Name:         program_message.c
 *    Description:  What the program before left this one (#1138): the variable program_exec() writes it in, and the start of
 *                  the VDPs that leaves the picture on screen
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The message is a variable of the new program's own, which the old one writes once the new one's bytes are in place: the
 *    file has it empty, so a program the BIOS started finds none, and no address or mark is agreed on.
 */

#include <sys/cdefs.h>

#include <vdp.h>

#include "program.h"
#include "program/program_file.h"

typedef struct program_message {
	uint32_t flags;
	uint32_t size;
	uint32_t words[PROGRAM_MESSAGE_SIZE_MAX / sizeof(uint32_t)];
} program_message_t;

// In .data and not in .bss, though it is all zeros: the start clears .bss after the message is written. Volatile: nothing in
// this program writes it. satsym finds it by its name (program_file.h).
volatile program_message_t __janus_program_message __attribute__ ((section(".data.janus_program_message"), used,
    aligned(4))) = { .flags = 0 };

_Static_assert(offsetof(program_message_t, words) == PROGRAM_FILE_MESSAGE_HEADER_SIZE, "the message's header");

const void *
program_message_get(size_t *size)
{
	const size_t bytes = __janus_program_message.size;

	if (size != NULL) {
		*size = bytes;
	}

	return (bytes == 0) ? NULL : (const void *)(uintptr_t)__janus_program_message.words;
}

bool
program_picture_kept(void)
{
	return ((__janus_program_message.flags & PROGRAM_FILE_FLAG_PICTURE_KEPT) != 0);
}

// The start's step for the VDPs (kernel/sys/init.c), in the place of vdp_init.c's, which is weak: only a program that asks for
// its message has this one, and the others' start is byte for byte what it was.
//
// build-files.mk has this file after vdp_init.c, not with program.c: ld takes the first member of libjanus.a that defines a
// symbol, weak or not, so with this one first every program had it, its variable and 768 bytes more. programs.py's QUIET, a
// program that must be refused a message, is what says so.
void
__vdp_init(void)
{
	extern void __vdp_init_cleared(void);
	extern void __vdp_init_kept(void);

	if (!program_picture_kept()) {
		__vdp_init_cleared();
		return;
	}

	// The kept start writes one word of VRAM, the back screen's colour at its default place, where the picture's own may
	// be: put back, in the V blank, where the VDP2 reads none.
	volatile uint16_t * const back = (volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1FFFE);

	vdp2_tvmd_vblank_in_next_wait(1);

	const uint16_t color = *back;

	__vdp_init_kept();

	*back = color;
}
