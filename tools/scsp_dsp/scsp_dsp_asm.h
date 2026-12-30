/**
 *    Name:         scsp_dsp_asm.h
 *    Description:  The assembler of the SCSP's DSP (#1240): a program's text into the words of COEF, MADRS and MPRO,
 *                  with the hardware's clashes refused with their line
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    tools/scsp_dsp/README.md has the language and the checks; scsp_dsp_isa.h the fields.
 */

#ifndef SATSCSP_SCSP_DSP_ASM_H
#define SATSCSP_SCSP_DSP_ASM_H

#include <stddef.h>
#include <stdint.h>

#include "scsp_dsp_isa.h"

/* This tool's bounds, not the hardware's. */
#define SCSP_DSP_NAME_MAX		31
#define SCSP_DSP_LINE_MAX		512

/* A word of COEF or MADRS: its value (a coefficient's in 4096ths) and its name, empty for one written as a number. */
typedef struct {
	int32_t value;
	char name[SCSP_DSP_NAME_MAX + 1];
} ScspDspSlot;

typedef struct {
	uint16_t words[SCSP_DSP_ISA_STEPS * SCSP_DSP_ISA_STEP_WORDS];
	uint32_t step_count;
	/* Each step's source line, from 1, and its text as assembled (a macro's parameters put in). */
	int lines[SCSP_DSP_ISA_STEPS];
	char texts[SCSP_DSP_ISA_STEPS][SCSP_DSP_LINE_MAX];
	ScspDspSlot coefs[SCSP_DSP_ISA_COEFS];
	uint32_t coef_count;
	ScspDspSlot addresses[SCSP_DSP_ISA_ADDRESSES];
	uint32_t address_count;
	/* RBL, and the ring's length in words. */
	uint32_t rbl;
	uint32_t ring_words;
	/* Whether a step reads the ring as a float (no NOFL): then 0000H there isn't silence but half of full scale, and
	 * SCSP_DSP_RING_SILENCE_FLOAT is. */
	int ring_float;
	/* Whether a step writes sound RAM (then SCSP_DSP_RING_NONE won't do). */
	int writes_memory;
	/* The words from the ring's start the table accesses reach, 0 with none. */
	uint32_t table_words;
	/* Whether an access adds ADRS_REG, which only the program's run knows. */
	int adrs_used;
} ScspDspProgram;

/* Assembles source (the whole text, ended by 0) into program. name is the source's name for the messages. Returns 0,
 * or -1 with the first error in message ("name:line: ...", size bytes). */
int scsp_dsp_assemble(const char *source, const char *name, ScspDspProgram *program, char *message, size_t size);

#endif
