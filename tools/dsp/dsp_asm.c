/**
 *    Name:         dsp_asm.c
 *    Description:  The SCU DSP's assembler (#49): see dsp_asm.h for the language. The fields are dsp_isa.h's, from
 *                  the SCU User's Manual's chapter 4.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Two passes over the lines. Every command is one word, so the first pass gives each label its address without
 *    encoding anything; it also works out the names and the ORGs, which is why those can only use what is defined
 *    above them. The second pass encodes, with every label known.
 *
 *    Written from the manual's command pages; no other assembler's code was read.
 */

#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "dsp_asm.h"

// This tool's bounds: the tokens of a line, the names a program defines (labels and numbers).
#define LINE_TOKENS_MAX			64
#define SYMBOLS_MAX			512
// What a comment starts with.
#define COMMENT_CHAR			';'
// The passes.
#define PASS_ADDRESSES			1
#define PASS_ENCODE			2

typedef enum {
	TOKEN_END,
	TOKEN_NAME,
	TOKEN_NUMBER,
	TOKEN_PUNCTUATION
} TokenKind;

typedef struct {
	TokenKind kind;
	// A name as written, or the punctuation's characters ("<<" and ">>" are one token).
	char text[DSP_NAME_MAX + 1];
	int64_t value;
} Token;

typedef struct {
	char name[DSP_NAME_MAX + 1];
	int64_t value;
} Symbol;

typedef struct {
	const char *name;
	int line;
	int pass;
	Token tokens[LINE_TOKENS_MAX + 1];
	int at;
	Symbol symbols[SYMBOLS_MAX];
	int symbol_count;
	uint32_t address;
	DspProgram *program;
	char *message;
	size_t size;
} Assembler;

// Where the first error goes back to: dsp_assemble. Apart from the Assembler, whose layout its alignment would pad.
static jmp_buf failed;

// The words the language keeps for itself: no label or name may be one.
static const char * const RESERVED[] = {
	"NOP", "AND", "OR", "XOR", "ADD", "SUB", "AD2", "SR", "RR", "SL", "RL", "RL8",
	"MOV", "CLR", "MVI", "JMP", "BTM", "LPS", "END", "ENDI", "ORG", "DW",
	"M0", "M1", "M2", "M3", "MC0", "MC1", "MC2", "MC3",
	"X", "Y", "P", "A", "RX", "PL", "RA0", "WA0", "LOP", "TOP", "CT0", "CT1", "CT2", "CT3", "PC",
	"MUL", "ALU", "ALL", "ALH", "D0", "PRG",
	"Z", "NZ", "S", "NS", "C", "NC", "T0", "NT0", "ZS", "NZS"
};

typedef struct {
	const char *name;
	uint32_t code;
} Code;

static const Code ALU_CODES[] = {
	{ "NOP", DSP_ALU_NOP }, { "AND", DSP_ALU_AND }, { "OR", DSP_ALU_OR }, { "XOR", DSP_ALU_XOR },
	{ "ADD", DSP_ALU_ADD }, { "SUB", DSP_ALU_SUB }, { "AD2", DSP_ALU_AD2 }, { "SR", DSP_ALU_SR },
	{ "RR", DSP_ALU_RR }, { "SL", DSP_ALU_SL }, { "RL", DSP_ALU_RL }, { "RL8", DSP_ALU_RL8 }
};

// The data RAM sources of the X, Y and D1 buses and of a DMA's count: the code is the same on all of them.
static const Code RAM_SOURCES[] = {
	{ "M0", 0 }, { "M1", 1 }, { "M2", 2 }, { "M3", 3 },
	{ "MC0", DSP_BUS_SOURCE_INCREMENT | 0 }, { "MC1", DSP_BUS_SOURCE_INCREMENT | 1 },
	{ "MC2", DSP_BUS_SOURCE_INCREMENT | 2 }, { "MC3", DSP_BUS_SOURCE_INCREMENT | 3 }
};

static const Code D1_DESTS[] = {
	{ "MC0", DSP_DEST_MC0 + 0 }, { "MC1", DSP_DEST_MC0 + 1 }, { "MC2", DSP_DEST_MC0 + 2 }, { "MC3", DSP_DEST_MC0 + 3 },
	{ "RX", DSP_DEST_RX }, { "PL", DSP_DEST_PL }, { "RA0", DSP_DEST_RA0 }, { "WA0", DSP_DEST_WA0 },
	{ "LOP", DSP_DEST_LOP }, { "TOP", DSP_DEST_TOP },
	{ "CT0", DSP_DEST_CT0 + 0 }, { "CT1", DSP_DEST_CT0 + 1 }, { "CT2", DSP_DEST_CT0 + 2 }, { "CT3", DSP_DEST_CT0 + 3 }
};

static const Code MVI_DESTS[] = {
	{ "MC0", DSP_DEST_MC0 + 0 }, { "MC1", DSP_DEST_MC0 + 1 }, { "MC2", DSP_DEST_MC0 + 2 }, { "MC3", DSP_DEST_MC0 + 3 },
	{ "RX", DSP_DEST_RX }, { "PL", DSP_DEST_PL }, { "RA0", DSP_DEST_RA0 }, { "WA0", DSP_DEST_WA0 },
	{ "LOP", DSP_DEST_LOP }, { "PC", DSP_DEST_PC }
};

static const Code STATUSES[] = {
	{ "Z", DSP_STATUS_TRUE | DSP_STATUS_Z }, { "NZ", DSP_STATUS_Z },
	{ "S", DSP_STATUS_TRUE | DSP_STATUS_S }, { "NS", DSP_STATUS_S },
	{ "C", DSP_STATUS_TRUE | DSP_STATUS_C }, { "NC", DSP_STATUS_C },
	{ "T0", DSP_STATUS_TRUE | DSP_STATUS_T0 }, { "NT0", DSP_STATUS_T0 },
	{ "ZS", DSP_STATUS_TRUE | DSP_STATUS_ZS }, { "NZS", DSP_STATUS_ZS }
};

static const int DMA_ADD_NUMBERS[DSP_DMA_ADD_MODES] = DSP_DMA_ADD_NUMBERS;

#define COUNT_OF(array) ((int)(sizeof(array) / sizeof((array)[0])))

// The first error ends the assembly: its text into the caller's message, and back to dsp_assemble.
static _Noreturn void
fail(Assembler *a, const char *format, ...)
{
	va_list ap;
	int n = snprintf(a->message, a->size, "%s:%d: ", a->name, a->line);

	if (n > 0 && (size_t)n < a->size) {
		va_start(ap, format);
		vsnprintf(a->message + n, a->size - (size_t)n, format, ap);
		va_end(ap);
	}
	longjmp(failed, 1);
}

// A warning goes on the program's list, in the encoding pass only, so each is said once.
static void
warn(Assembler *a, const char *format, ...)
{
	va_list ap;
	char *w = a->program->warnings;
	size_t used = strlen(w);

	if (a->pass != PASS_ENCODE || used >= DSP_WARNINGS_MAX - 1) {
		return;
	}
	int n = snprintf(w + used, DSP_WARNINGS_MAX - used, "%s:%d: warning: ", a->name, a->line);
	if (n > 0 && used + (size_t)n < DSP_WARNINGS_MAX - 1) {
		used += (size_t)n;
		va_start(ap, format);
		n = vsnprintf(w + used, DSP_WARNINGS_MAX - used, format, ap);
		va_end(ap);
		if (n > 0 && used + (size_t)n < DSP_WARNINGS_MAX - 1) {
			used += (size_t)n;
			snprintf(w + used, DSP_WARNINGS_MAX - used, "\n");
		}
	}
}

// Two names compared without their case: the language's own words are in either.
static int
same_word(const char *a, const char *b)
{
	while (*a && *b) {
		if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) {
			return 0;
		}
		a++;
		b++;
	}
	return *a == *b;
}

static int
is_reserved(const char *name)
{
	for (int i = 0; i < COUNT_OF(RESERVED); i++) {
		if (same_word(name, RESERVED[i])) {
			return 1;
		}
	}
	// DMA, DMAH and their add numbers: the whole family.
	return toupper((unsigned char)name[0]) == 'D' && toupper((unsigned char)name[1]) == 'M'
		&& toupper((unsigned char)name[2]) == 'A';
}

// The code of name in a table, or -1.
static int
code_of(const Code *table, int count, const char *name)
{
	for (int i = 0; i < count; i++) {
		if (same_word(name, table[i].name)) {
			return (int)table[i].code;
		}
	}
	return -1;
}

static int
digit_value(int c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

// Splits a line (up to its end or its comment) into the assembler's tokens, ended by a TOKEN_END.
static void
tokenize(Assembler *a, const char *line, size_t length)
{
	size_t i = 0;
	int count = 0;

	while (i < length && line[i] != COMMENT_CHAR) {
		const unsigned char c = (unsigned char)line[i];
		if (isspace(c)) {
			i++;
			continue;
		}
		if (count == LINE_TOKENS_MAX) {
			fail(a, "more than %d tokens on a line", LINE_TOKENS_MAX);
		}
		Token *t = &a->tokens[count++];
		t->value = 0;
		t->text[0] = '\0';

		const int hex_dollar = (c == '$' && i + 1 < length && digit_value((unsigned char)line[i + 1]) >= 0);
		if (isdigit(c) || hex_dollar) {
			int base = 10;
			if (hex_dollar) {
				base = 16;
				i += 1;
			} else if (c == '0' && i + 1 < length && (line[i + 1] == 'x' || line[i + 1] == 'X')) {
				base = 16;
				i += 2;
			} else if (c == '0' && i + 1 < length && (line[i + 1] == 'b' || line[i + 1] == 'B')) {
				base = 2;
				i += 2;
			}
			const size_t first = i;
			int64_t value = 0;
			while (i < length) {
				const int d = digit_value((unsigned char)line[i]);
				if (d < 0 || d >= base) {
					break;
				}
				value = value * base + d;
				// No number of a DSP program needs more than 32 bits: past that, an error, not a wrap.
				if (value > (int64_t)0xFFFFFFFF) {
					fail(a, "a number over 32 bits");
				}
				i++;
			}
			if (i == first || (i < length && (isalnum((unsigned char)line[i]) || line[i] == '_'))) {
				fail(a, "a number that is not one");
			}
			t->kind = TOKEN_NUMBER;
			t->value = value;
		} else if (isalpha(c) || c == '_' || c == '.') {
			size_t n = 0;
			while (i < length && (isalnum((unsigned char)line[i]) || line[i] == '_' || line[i] == '.')) {
				if (n == DSP_NAME_MAX) {
					fail(a, "a name longer than %d characters", DSP_NAME_MAX);
				}
				t->text[n++] = line[i++];
			}
			t->text[n] = '\0';
			t->kind = TOKEN_NAME;
		} else {
			t->kind = TOKEN_PUNCTUATION;
			t->text[0] = (char)c;
			t->text[1] = '\0';
			if ((c == '<' || c == '>') && i + 1 < length && line[i + 1] == (char)c) {
				t->text[1] = (char)c;
				t->text[2] = '\0';
				i++;
			} else if (strchr(",:=()[]+-*/%&|^~", c) == NULL) {
				fail(a, "'%c' is not part of the language", c);
			}
			i++;
		}
	}
	a->tokens[count].kind = TOKEN_END;
	a->tokens[count].text[0] = '\0';
	a->at = 0;
}

static Token *
peek(Assembler *a)
{
	return &a->tokens[a->at];
}

static int
peek_is(Assembler *a, const char *punctuation)
{
	const Token *t = peek(a);

	return t->kind == TOKEN_PUNCTUATION && strcmp(t->text, punctuation) == 0;
}

static int
accept(Assembler *a, const char *punctuation)
{
	if (peek_is(a, punctuation)) {
		a->at++;
		return 1;
	}
	return 0;
}

static void
expect(Assembler *a, const char *punctuation)
{
	if (!accept(a, punctuation)) {
		fail(a, "'%s' expected", punctuation);
	}
}

static Symbol *
symbol_find(Assembler *a, const char *name)
{
	for (int i = 0; i < a->symbol_count; i++) {
		if (strcmp(a->symbols[i].name, name) == 0) {
			return &a->symbols[i];
		}
	}
	return NULL;
}

// Defines a name in the first pass; the second finds them all defined.
static void
symbol_define(Assembler *a, const char *name, int64_t value)
{
	if (a->pass != PASS_ADDRESSES) {
		return;
	}
	if (is_reserved(name)) {
		fail(a, "'%s' is a word of the language, not a name", name);
	}
	if (symbol_find(a, name) != NULL) {
		fail(a, "'%s' is defined twice", name);
	}
	if (a->symbol_count == SYMBOLS_MAX) {
		fail(a, "more than %d names", SYMBOLS_MAX);
	}
	Symbol *s = &a->symbols[a->symbol_count++];
	snprintf(s->name, sizeof(s->name), "%s", name);
	s->value = value;
}

static int64_t expression(Assembler *a);

// A number, a name, a parenthesis, or one of those with a sign or a complement before it.
static int64_t
unary(Assembler *a)
{
	Token *t = peek(a);

	if (accept(a, "-")) {
		return -unary(a);
	}
	if (accept(a, "+")) {
		return unary(a);
	}
	if (accept(a, "~")) {
		return ~unary(a);
	}
	if (accept(a, "(")) {
		const int64_t value = expression(a);
		expect(a, ")");
		return value;
	}
	if (t->kind == TOKEN_NUMBER) {
		a->at++;
		return t->value;
	}
	if (t->kind == TOKEN_NAME) {
		const Symbol *s = symbol_find(a, t->text);
		if (is_reserved(t->text)) {
			fail(a, "'%s' where a number goes", t->text);
		}
		if (s == NULL) {
			// The first pass reaches here only from a name's or an ORG's expression (dsp_assemble).
			fail(a, (a->pass == PASS_ADDRESSES) ? "'%s' is not defined above this line" : "'%s' is not defined", t->text);
		}
		a->at++;
		return s->value;
	}
	fail(a, "a number expected");
}

// The binary operators, by C's precedence: level 0 the loosest.
#define PRECEDENCE_LEVELS 6

static int64_t
binary(Assembler *a, int level)
{
	static const char * const OPERATORS[PRECEDENCE_LEVELS][4] = {
		{ "|", NULL }, { "^", NULL }, { "&", NULL }, { "<<", ">>", NULL }, { "+", "-", NULL }, { "*", "/", "%", NULL }
	};

	if (level == PRECEDENCE_LEVELS) {
		return unary(a);
	}
	int64_t value = binary(a, level + 1);
	for (;;) {
		const char *op = NULL;
		for (int i = 0; OPERATORS[level][i] != NULL; i++) {
			if (peek_is(a, OPERATORS[level][i])) {
				op = OPERATORS[level][i];
				break;
			}
		}
		if (op == NULL) {
			return value;
		}
		a->at++;
		const int64_t right = binary(a, level + 1);
		switch (op[0]) {
		case '|':
			value |= right;
			break;
		case '^':
			value ^= right;
			break;
		case '&':
			value &= right;
			break;
		case '<':
		case '>':
			if (right < 0 || right > 32) {
				fail(a, "a shift by %lld", (long long)right);
			}
			// A left shift of a negative value is not C's to define: multiply instead.
			value = (op[0] == '<') ? value * ((int64_t)1 << right) : value >> right;
			break;
		case '+':
			value += right;
			break;
		case '-':
			value -= right;
			break;
		case '*':
			value *= right;
			break;
		default:
			if (right == 0) {
				fail(a, "a division by zero");
			}
			value = (op[0] == '/') ? value / right : value % right;
			break;
		}
		// Every value of a DSP program fits in 32 bits, signed or not: what leaves that range is a mistake.
		if (value > (int64_t)0xFFFFFFFF || value < -(int64_t)0x80000000) {
			fail(a, "a value over 32 bits");
		}
	}
}

static int64_t
expression(Assembler *a)
{
	return binary(a, 0);
}

// value in a field of bits, taken as signed or as unsigned: an address of 25 bits and a negative value of 25 bits
// both go in a 25-bit immediate. Fails when it is neither.
static uint32_t
field(Assembler *a, int64_t value, int bits, const char *what)
{
	const int64_t lowest = -((int64_t)1 << (bits - 1));
	const int64_t highest = ((int64_t)1 << bits) - 1;

	if (value < lowest || value > highest) {
		fail(a, "%s %lld does not fit in %d bits", what, (long long)value, bits);
	}
	return (uint32_t)value & (uint32_t)highest;
}

// A register or status name in table, in brackets or not: its code, or -1 with nothing taken.
static int
operand_in(Assembler *a, const Code *table, int count)
{
	const int start = a->at;
	const int bracket = accept(a, "[");
	const Token *t = peek(a);

	if (t->kind == TOKEN_NAME) {
		const int code = code_of(table, count, t->text);
		if (code >= 0) {
			a->at++;
			if (bracket) {
				expect(a, "]");
			}
			return code;
		}
	}
	a->at = start;
	return -1;
}

// The name at the cursor, in brackets or not, when it is word: taken, 1; otherwise nothing taken, 0.
static int
operand_is(Assembler *a, const char *word)
{
	const Code one[] = { { word, 0 } };

	return operand_in(a, one, 1) == 0;
}

// What an operation command has so far: each part may be given once.
typedef struct {
	int alu;
	int x_to_rx;
	int x_p;
	int x_source;
	int y_to_ry;
	int y_a;
	int y_source;
	int d1;
	uint32_t d1_bits;
} Operation;

#define PART_UNSET (-1)

// The X bus has one source field for MOV s,X and MOV s,P, and the Y bus one for MOV s,Y and MOV s,A.
static void
bus_source_set(Assembler *a, int *field_source, int source, const char *bus)
{
	if (*field_source != PART_UNSET && *field_source != source) {
		fail(a, "two sources on the %s bus: its two transfers read the same one", bus);
	}
	*field_source = source;
}

// One MOV of an operation command, after its mnemonic.
static void
operation_mov(Assembler *a, Operation *op)
{
	static const Code D1_SOURCES_EXTRA[] = { { "ALL", DSP_SOURCE_ALL }, { "ALH", DSP_SOURCE_ALH } };

	if (operand_is(a, "MUL")) {
		expect(a, ",");
		if (!operand_is(a, "P")) {
			fail(a, "MOV MUL goes to P");
		}
		if (op->x_p != PART_UNSET) {
			fail(a, "two transfers into P");
		}
		op->x_p = DSP_X_P_MUL;
		return;
	}
	if (operand_is(a, "ALU")) {
		expect(a, ",");
		if (!operand_is(a, "A")) {
			fail(a, "MOV ALU goes to A");
		}
		if (op->y_a != PART_UNSET) {
			fail(a, "two operations on A");
		}
		op->y_a = DSP_Y_A_ALU;
		return;
	}

	int source = operand_in(a, RAM_SOURCES, COUNT_OF(RAM_SOURCES));
	int d1_only = 0;
	if (source < 0) {
		source = operand_in(a, D1_SOURCES_EXTRA, COUNT_OF(D1_SOURCES_EXTRA));
		d1_only = (source >= 0);
	}

	if (source < 0) {
		// Not a register: MOV simm,d.
		const int64_t value = expression(a);
		expect(a, ",");
		const int dest = operand_in(a, D1_DESTS, COUNT_OF(D1_DESTS));
		if (dest < 0) {
			fail(a, "a number moves to MC0-MC3, RX, PL, RA0, WA0, LOP, TOP or CT0-CT3");
		}
		if (value < DSP_D1_IMMEDIATE_MIN || value > DSP_D1_IMMEDIATE_MAX) {
			fail(a, "MOV's number %lld is not %d to %d: MVI takes a longer one", (long long)value,
				DSP_D1_IMMEDIATE_MIN, DSP_D1_IMMEDIATE_MAX);
		}
		if (op->d1 != PART_UNSET) {
			fail(a, "two transfers on the D1 bus");
		}
		op->d1 = DSP_D1_IMMEDIATE;
		op->d1_bits = ((uint32_t)dest << DSP_D1_DEST_SHIFT) | ((uint32_t)value & DSP_D1_IMMEDIATE_MASK);
		return;
	}

	expect(a, ",");
	if (!d1_only && operand_is(a, "X")) {
		if (op->x_to_rx != PART_UNSET) {
			fail(a, "two transfers into X");
		}
		op->x_to_rx = 1;
		bus_source_set(a, &op->x_source, source, "X");
	} else if (!d1_only && operand_is(a, "P")) {
		if (op->x_p != PART_UNSET) {
			fail(a, "two transfers into P");
		}
		op->x_p = DSP_X_P_RAM;
		bus_source_set(a, &op->x_source, source, "X");
	} else if (!d1_only && operand_is(a, "Y")) {
		if (op->y_to_ry != PART_UNSET) {
			fail(a, "two transfers into Y");
		}
		op->y_to_ry = 1;
		bus_source_set(a, &op->y_source, source, "Y");
	} else if (!d1_only && operand_is(a, "A")) {
		if (op->y_a != PART_UNSET) {
			fail(a, "two operations on A");
		}
		op->y_a = DSP_Y_A_RAM;
		bus_source_set(a, &op->y_source, source, "Y");
	} else {
		const int dest = operand_in(a, D1_DESTS, COUNT_OF(D1_DESTS));
		if (dest < 0) {
			fail(a, d1_only ? "ALL and ALH move to MC0-MC3, RX, PL, RA0, WA0, LOP, TOP or CT0-CT3"
				: "data RAM moves to X, P, Y, A, MC0-MC3, RX, PL, RA0, WA0, LOP, TOP or CT0-CT3");
		}
		if (op->d1 != PART_UNSET) {
			fail(a, "two transfers on the D1 bus");
		}
		op->d1 = DSP_D1_SOURCE;
		op->d1_bits = ((uint32_t)dest << DSP_D1_DEST_SHIFT) | (uint32_t)source;
	}
}

// An operation command: its parts in any order, to the end of the line.
static uint32_t
operation(Assembler *a)
{
	Operation op = { PART_UNSET, PART_UNSET, PART_UNSET, PART_UNSET, PART_UNSET, PART_UNSET, PART_UNSET, PART_UNSET, 0 };

	while (peek(a)->kind != TOKEN_END) {
		const Token *t = peek(a);
		if (t->kind != TOKEN_NAME) {
			fail(a, "an operation expected, not '%s'", t->text);
		}
		const int alu = code_of(ALU_CODES, COUNT_OF(ALU_CODES), t->text);
		if (alu >= 0) {
			if (op.alu != PART_UNSET) {
				fail(a, "two ALU operations in one command");
			}
			op.alu = alu;
			a->at++;
		} else if (same_word(t->text, "CLR")) {
			a->at++;
			if (!operand_is(a, "A")) {
				fail(a, "CLR clears A");
			}
			if (op.y_a != PART_UNSET) {
				fail(a, "two operations on A");
			}
			op.y_a = DSP_Y_A_CLEAR;
		} else if (same_word(t->text, "MOV")) {
			a->at++;
			operation_mov(a, &op);
		} else {
			fail(a, "'%s' is not a command", t->text);
		}
	}

	uint32_t word = DSP_CLASS_OPERATION << DSP_CLASS_SHIFT;
	if (op.alu != PART_UNSET) {
		word |= (uint32_t)op.alu << DSP_ALU_SHIFT;
	}
	if (op.x_to_rx != PART_UNSET) {
		word |= DSP_X_TO_RX;
	}
	if (op.x_p != PART_UNSET) {
		word |= (uint32_t)op.x_p << DSP_X_P_SHIFT;
	}
	if (op.x_source != PART_UNSET) {
		word |= (uint32_t)op.x_source << DSP_X_SOURCE_SHIFT;
	}
	if (op.y_to_ry != PART_UNSET) {
		word |= DSP_Y_TO_RY;
	}
	if (op.y_a != PART_UNSET) {
		word |= (uint32_t)op.y_a << DSP_Y_A_SHIFT;
	}
	if (op.y_source != PART_UNSET) {
		word |= (uint32_t)op.y_source << DSP_Y_SOURCE_SHIFT;
	}
	if (op.d1 != PART_UNSET) {
		word |= ((uint32_t)op.d1 << DSP_D1_SHIFT) | op.d1_bits;
	}
	return word;
}

// MVI imm,d[,status], after its mnemonic.
static uint32_t
load_immediate(Assembler *a)
{
	const int64_t value = expression(a);
	expect(a, ",");
	const int dest = operand_in(a, MVI_DESTS, COUNT_OF(MVI_DESTS));
	if (dest < 0) {
		fail(a, "MVI moves to MC0-MC3, RX, PL, RA0, WA0, LOP or PC");
	}
	uint32_t word = (DSP_CLASS_MVI << DSP_CLASS_SHIFT) | ((uint32_t)dest << DSP_MVI_DEST_SHIFT);

	if (accept(a, ",")) {
		const int status = operand_in(a, STATUSES, COUNT_OF(STATUSES));
		if (status < 0) {
			fail(a, "a status expected: Z NZ S NS C NC T0 NT0 ZS NZS");
		}
		word |= DSP_MVI_CONDITIONAL | ((uint32_t)status << DSP_MVI_STATUS_SHIFT)
			| field(a, value, DSP_MVI_CONDITIONAL_BITS, "a conditional MVI's number");
	} else {
		word |= field(a, value, DSP_MVI_IMMEDIATE_BITS, "MVI's number");
	}
	return word;
}

// DMA and DMAH with their add number: mnemonic is the whole name ("DMA", "DMAH16"...). Returns 0 if it is not one.
static int
dma(Assembler *a, const char *mnemonic, uint32_t *word_out)
{
	static const Code DMA_RAMS[] = { { "M0", 0 }, { "M1", 1 }, { "M2", 2 }, { "M3", 3 } };
	const char *rest = mnemonic + 3;
	uint32_t word = DSP_KIND_DMA << DSP_KIND_SHIFT;
	int add = DSP_DMA_ADD_DEFAULT;
	int mode = -1;

	if (!(toupper((unsigned char)mnemonic[0]) == 'D' && toupper((unsigned char)mnemonic[1]) == 'M'
		&& toupper((unsigned char)mnemonic[2]) == 'A')) {
		return 0;
	}
	if (toupper((unsigned char)*rest) == 'H') {
		word |= DSP_DMA_HOLD;
		rest++;
	}
	if (*rest != '\0') {
		add = 0;
		for (const char *p = rest; *p; p++) {
			// Past the largest add number there is none to find, however many digits follow.
			if (!isdigit((unsigned char)*p) || add > DMA_ADD_NUMBERS[DSP_DMA_ADD_MODES - 1]) {
				return 0;
			}
			add = add * 10 + (*p - '0');
		}
	}
	for (int i = 0; i < DSP_DMA_ADD_MODES; i++) {
		if (DMA_ADD_NUMBERS[i] == add) {
			mode = i;
		}
	}
	if (mode < 0) {
		fail(a, "the address add number %d is not 0, 1, 2, 4, 8, 16, 32 or 64", add);
	}
	word |= (uint32_t)mode << DSP_DMA_ADD_SHIFT;

	// The two ends: D0 first is a transfer into the DSP.
	int ram;
	int program_ram = 0;
	const int from_d0 = operand_is(a, "D0");
	if (from_d0) {
		expect(a, ",");
		program_ram = operand_is(a, "PRG");
		ram = program_ram ? 0 : operand_in(a, DMA_RAMS, COUNT_OF(DMA_RAMS));
		if (ram < 0) {
			fail(a, "a DMA from D0 goes to M0-M3 or PRG");
		}
	} else {
		ram = operand_in(a, DMA_RAMS, COUNT_OF(DMA_RAMS));
		if (ram < 0) {
			fail(a, "a DMA is D0,ram,count or ram,D0,count, ram M0-M3");
		}
		expect(a, ",");
		if (!operand_is(a, "D0")) {
			fail(a, "a DMA from the DSP's RAM goes to D0");
		}
		word |= DSP_DMA_TO_D0;
	}
	if (program_ram) {
		word |= DSP_DMA_PROGRAM_RAM;
	} else {
		word |= (uint32_t)ram << DSP_DMA_RAM_SHIFT;
	}
	expect(a, ",");

	// The count: a data RAM word, or a number.
	const int count_source = operand_in(a, RAM_SOURCES, COUNT_OF(RAM_SOURCES));
	if (count_source >= 0) {
		word |= DSP_DMA_COUNT_RAM | (uint32_t)count_source;
	} else {
		const int64_t count = expression(a);
		if (count < 0 || count > (int64_t)DSP_DMA_COUNT_MASK) {
			fail(a, "a DMA's count %lld is not 0 to %lu", (long long)count, (unsigned long)DSP_DMA_COUNT_MASK);
		}
		if (count == 0) {
			//? The manual doesn't say what a count of 0 transfers (p. 133: the word count is 0 or
			//? the transfer ends when forced to stop); the native emulator transfers nothing.
			warn(a, "a DMA count of 0: the manual doesn't say what it transfers");
		}
		word |= (uint32_t)count;
	}

	// The manual's pages for a transfer into the DSP with its count in RAM or with hold show one add bit, bit
	// 15: "valid only for A-Bus, address add is 32 bit units" (p. 135, p. 137, p. 139).
	if (from_d0 && (word & (DSP_DMA_COUNT_RAM | DSP_DMA_HOLD)) && add > 1) {
		warn(a, "the manual gives this DMA the address add numbers 0 and 1 only");
	}
	*word_out = word;
	return 1;
}

// JMP [status,]address, after its mnemonic.
static uint32_t
jump(Assembler *a)
{
	uint32_t word = DSP_KIND_JMP << DSP_KIND_SHIFT;
	const int status = operand_in(a, STATUSES, COUNT_OF(STATUSES));

	if (status >= 0) {
		expect(a, ",");
		word |= DSP_JMP_CONDITIONAL | ((uint32_t)status << DSP_JMP_STATUS_SHIFT);
	}
	const int64_t address = expression(a);
	if (address < 0 || address > (int64_t)DSP_JMP_ADDRESS_MASK) {
		fail(a, "JMP's address %lld is not 0 to %lu", (long long)address, (unsigned long)DSP_JMP_ADDRESS_MASK);
	}
	return word | (uint32_t)address;
}

// Puts a word at the assembler's address and moves on.
static void
emit(Assembler *a, uint32_t word)
{
	if (a->address >= DSP_PROGRAM_WORDS) {
		fail(a, "the program is longer than the DSP's program RAM, %d commands", DSP_PROGRAM_WORDS);
	}
	if (a->pass == PASS_ENCODE) {
		a->program->words[a->address] = word;
		a->program->lines[a->address] = a->line;
	}
	a->address++;
	if (a->address > a->program->count) {
		a->program->count = a->address;
	}
}

// One line, already in tokens.
static void
line_assemble(Assembler *a)
{
	// name: and name = expression start with a name and that punctuation.
	while (peek(a)->kind == TOKEN_NAME && a->tokens[a->at + 1].kind == TOKEN_PUNCTUATION
		&& strcmp(a->tokens[a->at + 1].text, ":") == 0) {
		const Token *name = peek(a);
		if (a->pass == PASS_ADDRESSES) {
			if (a->program->label_count == DSP_LABELS_MAX) {
				fail(a, "more than %d labels", DSP_LABELS_MAX);
			}
			symbol_define(a, name->text, a->address);
			DspLabel *label = &a->program->labels[a->program->label_count++];
			snprintf(label->name, sizeof(label->name), "%s", name->text);
			label->address = a->address;
			label->line = a->line;
		}
		a->at += 2;
	}
	if (peek(a)->kind == TOKEN_NAME && a->tokens[a->at + 1].kind == TOKEN_PUNCTUATION
		&& strcmp(a->tokens[a->at + 1].text, "=") == 0) {
		const Token *name = peek(a);
		a->at += 2;
		const int pass = a->pass;
		// Worked out in the first pass, from what is defined above; the second pass has it already.
		if (pass == PASS_ADDRESSES) {
			symbol_define(a, name->text, expression(a));
		} else {
			(void)expression(a);
		}
		if (peek(a)->kind != TOKEN_END) {
			fail(a, "'%s' after the end of the expression", peek(a)->text);
		}
		return;
	}

	const Token *first = peek(a);
	if (first->kind == TOKEN_END) {
		return;
	}
	if (first->kind != TOKEN_NAME) {
		fail(a, "a command expected, not '%s'", first->text);
	}

	if (same_word(first->text, "ORG")) {
		a->at++;
		const int64_t address = expression(a);
		if (address < (int64_t)a->address || address > DSP_PROGRAM_WORDS) {
			fail(a, "ORG %lld is not from this address, %lu, to %d", (long long)address, (unsigned long)a->address,
				DSP_PROGRAM_WORDS);
		}
		// The gap stops a program that runs into it: END, as libjanus fills the program RAM it clears.
		while (a->address < (uint32_t)address) {
			const int line = a->line;
			a->line = 0;
			emit(a, DSP_WORD_END);
			a->line = line;
		}
	} else if (a->pass == PASS_ADDRESSES) {
		// Every command is one word: the first pass counts it and reads no further, since its operands may
		// name labels defined below.
		emit(a, DSP_WORD_NOP);
		return;
	} else if (same_word(first->text, "DW")) {
		a->at++;
		emit(a, field(a, expression(a), 32, "DW's word"));
	} else if (same_word(first->text, "MVI")) {
		a->at++;
		emit(a, load_immediate(a));
	} else if (same_word(first->text, "JMP")) {
		a->at++;
		emit(a, jump(a));
	} else if (same_word(first->text, "BTM")) {
		a->at++;
		emit(a, DSP_WORD_BTM);
	} else if (same_word(first->text, "LPS")) {
		a->at++;
		emit(a, DSP_WORD_LPS);
	} else if (same_word(first->text, "END")) {
		a->at++;
		emit(a, DSP_WORD_END);
	} else if (same_word(first->text, "ENDI")) {
		a->at++;
		emit(a, DSP_WORD_ENDI);
	} else {
		uint32_t word;
		a->at++;
		if (dma(a, first->text, &word)) {
			emit(a, word);
		} else {
			a->at--;
			emit(a, operation(a));
		}
	}

	if (peek(a)->kind != TOKEN_END) {
		fail(a, "'%s' after the end of the command", peek(a)->text);
	}
}

int
dsp_assemble(const char *source, const char *name, DspProgram *program, char *message, size_t size)
{
	// Static: the symbol table is too large for Windows' default 1 MB stack beside the caller's own (satdisc's
	// stack overflow of 18-11-2026, tools/tests/satdisc_test.py). The tool assembles one program at a time.
	static Assembler assembler;
	Assembler *a = &assembler;

	memset(a, 0, sizeof(*a));
	memset(program, 0, sizeof(*program));
	a->name = name;
	a->program = program;
	a->message = message;
	a->size = size;
	if (size != 0) {
		message[0] = '\0';
	}

	if (setjmp(failed)) {
		return -1;
	}

	for (a->pass = PASS_ADDRESSES; a->pass <= PASS_ENCODE; a->pass++) {
		const char *line = source;

		a->address = 0;
		a->line = 0;
		while (*line != '\0') {
			const char *end = line;
			while (*end != '\0' && *end != '\n') {
				end++;
			}
			a->line++;
			tokenize(a, line, (size_t)(end - line));
			line_assemble(a);
			line = (*end == '\n') ? end + 1 : end;
		}
	}
	return 0;
}
