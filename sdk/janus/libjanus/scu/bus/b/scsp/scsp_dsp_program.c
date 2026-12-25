/**
 *    Name:         scsp_dsp_program.c
 *    Description:  scsp_dsp_program_load(): a program of the program's own into the SCSP's DSP (scsp/dsp.h, #1019)
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Apart from what goes through the driver (scsp_sound_dsp.c), as scsp_dsp_stop() is: a program without the driver links
 *    this one.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scsp.h>
#include <scsp/dsp.h>
#include <scu/map.h>

#include "scsp-internal.h"

/* The DSP's registers by offset from the SCSP's first (ST-077-R2 p. 31-32). */
#define DSP_COEF		0x700
#define DSP_MADRS		0x780
#define DSP_MPRO		0x800

/* MWT, the step's write of sound RAM, in its third word. //? scsp/dsp.h. */
#define STEP_WORD_MEMORY	2
#define STEP_MWT		(1 << 14)

/* The words of a part, and zeros up to its last register. */
static void
_words_put(uint32_t offset, const uint16_t *words, uint32_t count, uint32_t all)
{
	volatile uint16_t * const registers = (volatile uint16_t *)SCSP(offset);

	for (uint32_t i = 0; i < all; i++) {
		registers[i] = (i < count) ? words[i] : 0;
	}
}

static bool
_part_right(const uint16_t *words, uint32_t count, uint32_t most)
{
	return (count <= most) && ((words != NULL) || (count == 0));
}

static bool
_memory_written(const scsp_dsp_program_t *program)
{
	for (uint32_t i = 0; i < program->step_count; i++) {
		if ((program->steps[(i * SCSP_DSP_STEP_WORDS) + STEP_WORD_MEMORY] & STEP_MWT) != 0) {
			return true;
		}
	}
	return false;
}

int32_t
scsp_dsp_program_load(const scsp_dsp_program_t *program, uint32_t ring)
{
	if ((program == NULL) || (program->step_count == 0) || (program->rbl > SCSP_RBL_MAX) ||
	    !_part_right(program->coef, program->coef_count, SCSP_DSP_COEF_MAX) ||
	    !_part_right(program->madrs, program->madrs_count, SCSP_DSP_MADRS_MAX) ||
	    !_part_right(program->steps, program->step_count, SCSP_DSP_STEPS_MAX)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	const bool with_ring = (ring != SCSP_DSP_RING_NONE);
	const uint32_t bytes = with_ring ? SCSP_RING_BUFFER_BYTES(program->rbl) : 0;

	/* The bytes are taken from the memory's size and not added to ring, which could wrap. */
	if (with_ring ? (((ring & SCSP_RBP_ALIGN_MASK) != 0) || (ring > (SCSP_SOUND_MEMORY_SIZE - bytes))) :
	    _memory_written(program)) {
		return SCSP_SOUND_ERROR_ARGUMENT;
	}

	scsp_dsp_stop();
	scsp_rbl_rbp_set(with_ring ? scsp_rbl_rbp_pack(program->rbl, ring) : scsp_rbl_rbp_pack(0, 0));

	volatile uint16_t * const memory = (volatile uint16_t *)SOUND_RAM(with_ring ? ring : 0);

	for (uint32_t i = 0; i < (bytes / sizeof(uint16_t)); i++) {
		memory[i] = 0;
	}

	_words_put(DSP_COEF, program->coef, program->coef_count, SCSP_DSP_COEF_MAX);
	_words_put(DSP_MADRS, program->madrs, program->madrs_count, SCSP_DSP_MADRS_MAX);
	/* The rest of MPRO is 0 since the stop. */
	_words_put(DSP_MPRO, program->steps, (uint32_t)program->step_count * SCSP_DSP_STEP_WORDS,
	    (uint32_t)program->step_count * SCSP_DSP_STEP_WORDS);

	return SCSP_SOUND_OK;
}
