/**
 *    Name:         scsp_dsp_program.c
 *    Description:  scsp_dsp_program_load(): a program of the program's own into the SCSP's DSP (scsp/dsp.h, #1019)
 *    Version:      0.2.0
 *    Created:      25-12-2026
 *    Modified:     30-12-2026 (0.2.0: the ring's silent word, TEMP and MEMS cleared, each step's
 *                  accesses written last, #1238)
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
/* TEMP, 128 words of 24 bits, and MEMS, 32: two words of the bus each, which the CPU writes too (ST-077-R2 p. 33,
 * Figure 4.7, and p. 107). */
#define DSP_TEMP		0xC00
#define DSP_TEMP_WORDS		(128 * 2)
#define DSP_MEMS		0xE00
#define DSP_MEMS_WORDS		(32 * 2)

/* A step's reads and writes of sound RAM, in its third word, and in its fourth whether the word goes as it is: without
 * NOFL it is a float. TABLE is an address outside the ring. //? scsp/dsp.h. */
#define STEP_WORD_MEMORY	2
#define STEP_TABLE		(1 << 15)
#define STEP_MWT		(1 << 14)
#define STEP_MRT		(1 << 13)
#define STEP_WORD_FORMAT	3
#define STEP_NOFL		(1 << 8)

/* The words of a part, and zeros up to its last register. */
static void
_words_put(uint32_t offset, const uint16_t *words, uint32_t count, uint32_t all)
{
	volatile uint16_t * const registers = (volatile uint16_t *)SCSP(offset);

	for (uint32_t i = 0; i < all; i++) {
		registers[i] = (i < count) ? words[i] : 0;
	}
}

/* The DSP runs while the steps are written, and may take a sample between two words of one: the word that reads or writes
 * sound RAM goes last, when the step already has its NOFL and its address. In the registers' order, a program that writes
 * its words as they are wrote a float for one sample, and the other way round: 1 to 6 loads of 200 left that word in the
 * ring on the native, heard an echo later. */
static void
_steps_put(const uint16_t *words, uint32_t count)
{
	static const uint8_t order[SCSP_DSP_STEP_WORDS] = { 0, 1, 3, STEP_WORD_MEMORY };
	volatile uint16_t * const registers = (volatile uint16_t *)SCSP(DSP_MPRO);

	for (uint32_t step = 0; step < count; step++) {
		for (uint32_t i = 0; i < SCSP_DSP_STEP_WORDS; i++) {
			const uint32_t at = (step * SCSP_DSP_STEP_WORDS) + order[i];

			registers[at] = words[at];
		}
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

uint16_t
scsp_dsp_program_ring_silence_get(const scsp_dsp_program_t *program)
{
	if ((program == NULL) || (program->steps == NULL) || (program->step_count > SCSP_DSP_STEPS_MAX)) {
		return 0;
	}

	/* What is heard of a ring nothing has written yet is what its reads make of the word: the reads decide, and not the
	 * writes. A read of TABLE is not of the ring. */
	for (uint32_t i = 0; i < program->step_count; i++) {
		const uint16_t * const step = &program->steps[i * SCSP_DSP_STEP_WORDS];

		if (((step[STEP_WORD_MEMORY] & (STEP_MRT | STEP_TABLE)) == STEP_MRT) &&
		    ((step[STEP_WORD_FORMAT] & STEP_NOFL) == 0)) {
			return SCSP_DSP_RING_SILENCE_FLOAT;
		}
	}
	return 0;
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
		memory[i] = program->ring_silence;
	}

	/* What the program before left there is heard by one that reads before it writes. After the stop, or it would write
	 * them again. */
	_words_put(DSP_TEMP, NULL, 0, DSP_TEMP_WORDS);
	_words_put(DSP_MEMS, NULL, 0, DSP_MEMS_WORDS);
	_words_put(DSP_COEF, program->coef, program->coef_count, SCSP_DSP_COEF_MAX);
	_words_put(DSP_MADRS, program->madrs, program->madrs_count, SCSP_DSP_MADRS_MAX);
	/* The rest of MPRO is 0 since the stop. */
	_steps_put(program->steps, program->step_count);

	return SCSP_SOUND_OK;
}
