/**
 *    Name:         dsp_asm.h
 *    Description:  The SCU DSP's assembler (#49): a program's text into the 32-bit words the SH-2 writes to the
 *                  DSP's program RAM, with the address of each label.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The language is the SCU User's Manual's (ST-97-R5-072694, chapter 4, Tables 4.1 to 4.4), one command a line:
 *
 *        ; a comment, to the end of the line
 *        name:                             a label: the address of the next command
 *        name = expression                 a name for a number
 *        ORG expression                    the next command's address (the gap is filled with END)
 *        DW expression                     a word as it is
 *        [ALU] [MOV ...] [CLR A] ...       an operation command: one ALU operation (NOP AND OR XOR ADD SUB AD2 SR RR
 *                                          SL RL RL8) and the bus transfers that run with it, in any order:
 *                                            X bus   MOV s,X    MOV MUL,P    MOV s,P
 *                                            Y bus   MOV s,Y    CLR A        MOV ALU,A    MOV s,A
 *                                            D1 bus  MOV simm,d              MOV s1,d
 *                                          s: M0-M3, MC0-MC3; s1: those, ALL, ALH; d: MC0-MC3 RX PL RA0 WA0 LOP TOP
 *                                          CT0-CT3; simm: -128 to 127
 *        MVI imm,d[,status]                d: MC0-MC3 RX PL RA0 WA0 LOP PC; status: Z NZ S NS C NC T0 NT0 ZS NZS
 *        DMA[H][n] D0,ram,count            from the D0 bus at RA0; ram: M0-M3, PRG; count: 0 to 255, or M0-M3,
 *        DMA[H][n] ram,D0,count            MC0-MC3; n the address add number: 0 1 2 4 8 16 32 64 (1 when left out)
 *        JMP [status,]address
 *        BTM   LPS   END   ENDI
 *
 *    Mnemonics and registers in either case; names as written. An operand may be in brackets, as the manual prints
 *    them. Numbers: decimal, 0x or $ hexadecimal, 0b binary. Expressions: + - * / % << >> & | ^ ~ and parentheses.
 *    A name used in an ORG or in another name's expression must be defined above it.
 */

#ifndef SATDSP_DSP_ASM_H
#define SATDSP_DSP_ASM_H

#include <stddef.h>
#include <stdint.h>
#include "dsp_isa.h"

// This tool's bounds, not the hardware's: a name's length, the labels a program may have (one a command at most
// is already more than any program uses), and the text of its warnings.
#define DSP_NAME_MAX			63
#define DSP_LABELS_MAX			DSP_PROGRAM_WORDS
#define DSP_WARNINGS_MAX		2048

typedef struct {
	char name[DSP_NAME_MAX + 1];
	uint32_t address;
	// The source line that defines it, from 1.
	int line;
} DspLabel;

typedef struct {
	// The program from address 0 to its last command: count words.
	uint32_t words[DSP_PROGRAM_WORDS];
	uint32_t count;
	// The source line of each word, from 1; 0 for a gap an ORG left.
	int lines[DSP_PROGRAM_WORDS];
	// The labels, in the order the source defines them.
	DspLabel labels[DSP_LABELS_MAX];
	uint32_t label_count;
	// What assembled but may not be what was meant, a line each ("name:line: warning: ..."); empty with none.
	char warnings[DSP_WARNINGS_MAX];
} DspProgram;

// Assembles source (the whole text, ended by 0) into program. name is the source's name for the messages.
// Returns 0, or -1 with the first error in message ("name:line: ...", size bytes).
int dsp_assemble(const char *source, const char *name, DspProgram *program, char *message, size_t size);

#endif
