/**
 *    Name:         scsp_dsp_asm.c
 *    Description:  The assembler of the SCSP's DSP (#1240): see scsp_dsp_asm.h, and README.md for the language
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each line of a step is turned into the fields of the step's 64 bits (scsp_dsp_isa.h): a field set twice with two
 *    values is two uses of one thing, and is refused there, whether the source named the field or an operation that
 *    sets it. What depends on other steps (when what was read is there, what SFT, FRC, Y_REG and ADRS hold) is checked
 *    once every step is known.
 *
 *    When things happen in a step comes from the native emulator, ScspEngine::_executeDsp in saturn-chevoz's
 *    src/scsp/scsp.cpp, since the manual doesn't give it (//?, scsp_dsp_isa.h): INPUTS is chosen first; the outputs
 *    (EFREG, TEMP, the memory's write, FRC, ADRS) take the shifter's output of the SFT the step before left; the
 *    step's product and sum make the new SFT; IWT takes what the last read left; then the access the step before
 *    started is done, and this step's one starts.
 */

#include <ctype.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scsp_dsp_asm.h"

/* This tool's bounds: a program's lines, the macros, their parameters and how deep one calls another, the names. */
#define LINES_MAX			4096
#define MACROS_MAX			64
#define PARAMS_MAX			16
#define DEPTH_MAX			8
#define SYMBOLS_MAX			512
#define CONTEXT_MAX			256
/* An address is 16 bits (MADRS). */
#define ADDRESS_MAX			0xFFFF
/* What a step says it does besides its fields, for the checks that need to know the source's meaning. */
#define SAID_PRODUCT			0x001	/* the step's product and sum were written: SFT holds what was meant */
#define SAID_ADDRESS_INPUT		0x002	/* "adrs = <input>" */
#define SAID_READ			0x004
#define SAID_WRITE			0x008
#define SAID_HELD			0x010

typedef struct {
	uint16_t value[FIELD_COUNT];
	uint32_t set;			/* a bit per field */
	uint32_t said;
	int line;
	char context[CONTEXT_MAX];	/* "name:line", and the macros' lines it came from */
} Step;

typedef struct {
	const char *name;
	const char *text;
	int line;
} Line;

typedef struct {
	char name[SCSP_DSP_NAME_MAX + 1];
	char params[PARAMS_MAX][SCSP_DSP_NAME_MAX + 1];
	uint32_t param_count;
	uint32_t first;			/* its lines, in the source's */
	uint32_t end;
} Macro;

/* A name that stands for a number: a "name = value", a .coef or a .address. */
typedef enum { SYMBOL_NUMBER, SYMBOL_COEF, SYMBOL_ADDRESS } SymbolKind;

typedef struct {
	char name[SCSP_DSP_NAME_MAX + 1];
	SymbolKind kind;
	double value;
	uint32_t slot;
} Symbol;

typedef struct {
	const char *source_name;
	ScspDspProgram *program;
	char *message;
	size_t message_size;
	jmp_buf fail;

	char *copy;
	char *lines[LINES_MAX];
	uint32_t line_count;

	Macro macros[MACROS_MAX];
	uint32_t macro_count;
	Symbol symbols[SYMBOLS_MAX];
	uint32_t symbol_count;

	Step steps[SCSP_DSP_ISA_STEPS];
	uint32_t step_count;
	int step_open;			/* the last step's line ended in ',': the next one is more of it */

	uint32_t mems_kept;		/* a bit per MEMS word */
	int frc_kept, yreg_kept, adrs_kept;
	uint32_t ring_words_asked;

	/* Where an error is now. */
	char context[CONTEXT_MAX];
} Assembly;

static const struct {
	const char *name;
	uint8_t word, bit, width;
} _fields[FIELD_COUNT] = {
#define FIELD_ENTRY(id, name, word, bit, width)	{ name, word, bit, width },
	SCSP_DSP_ISA_FIELDS(FIELD_ENTRY)
#undef FIELD_ENTRY
};

/* What the language keeps for itself: they can't name a number, a slot or a macro. */
static const char * const _reserved[] = {
	"acc", "out", "wrap", "temp", "ring", "table", "read", "nop", "frc", "adrs", "yreg", "yreg_hi", "yreg_lo",
	"inputs", "held", "coef", "address", "next", "adr", "nofl", "mems", "mixs", "exts", "efreg"
};

static _Noreturn void
_fail(Assembly *as, const char *format, ...)
{
	va_list args;
	const int at = snprintf(as->message, as->message_size, "%s: ", as->context);

	va_start(args, format);
	if ((at >= 0) && ((size_t)at < as->message_size)) {
		vsnprintf(as->message + at, as->message_size - (size_t)at, format, args);
	}
	va_end(args);
	longjmp(as->fail, 1);
}

static void
_context_step(Assembly *as, uint32_t step)
{
	snprintf(as->context, sizeof(as->context), "%s", as->steps[step].context);
}

static const char *
_skip(const char *p)
{
	while ((*p == ' ') || (*p == '\t')) {
		p++;
	}
	return p;
}

static int
_name_start(char c)
{
	return isalpha((unsigned char)c) || (c == '_');
}

static int
_name_char(char c)
{
	return isalnum((unsigned char)c) || (c == '_');
}

/* The name at *p, into name, and *p after it. 0 when there is none. */
static int
_name_take(Assembly *as, const char **p, char name[SCSP_DSP_NAME_MAX + 1])
{
	const char *s = _skip(*p);
	uint32_t n = 0;

	if (!_name_start(*s)) {
		return 0;
	}
	while (_name_char(*s)) {
		if (n == SCSP_DSP_NAME_MAX) {
			_fail(as, "a name is longer than %d characters", SCSP_DSP_NAME_MAX);
		}
		name[n++] = *s++;
	}
	name[n] = '\0';
	*p = s;
	return 1;
}

static int
_take(const char **p, char c)
{
	const char *s = _skip(*p);

	if (*s != c) {
		return 0;
	}
	*p = s + 1;
	return 1;
}

static void
_expect(Assembly *as, const char **p, char c)
{
	if (!_take(p, c)) {
		_fail(as, "'%c' expected at '%s'", c, _skip(*p));
	}
}

static Symbol *
_symbol_find(Assembly *as, const char *name)
{
	for (uint32_t i = 0; i < as->symbol_count; i++) {
		if (strcmp(as->symbols[i].name, name) == 0) {
			return &as->symbols[i];
		}
	}
	return NULL;
}

static double _expression(Assembly *as, const char **p);

/* A number (decimal, with a fraction, or 0x hexadecimal), a name, a parenthesised expression, or minus one of them. */
static double
_primary(Assembly *as, const char **p)
{
	const char *s = _skip(*p);
	double value;
	char name[SCSP_DSP_NAME_MAX + 1];

	if (*s == '-') {
		*p = s + 1;
		return -_primary(as, p);
	}
	if (*s == '(') {
		*p = s + 1;
		value = _expression(as, p);
		_expect(as, p, ')');
		return value;
	}
	if (isdigit((unsigned char)*s)) {
		char *end;

		if ((s[0] == '0') && ((s[1] == 'x') || (s[1] == 'X'))) {
			value = (double)strtoul(s + 2, &end, 16);
			if (end == s + 2) {
				_fail(as, "'%s' is not a number", s);
			}
		} else {
			value = strtod(s, &end);
		}
		if (_name_char(*end)) {
			_fail(as, "'%s' is not a number", s);
		}
		*p = end;
		return value;
	}
	*p = s;
	if (_name_take(as, p, name)) {
		const Symbol *symbol = _symbol_find(as, name);

		if (symbol == NULL) {
			_fail(as, "'%s' is not defined", name);
		}
		return symbol->value;
	}
	_fail(as, "a number expected at '%s'", s);
}

static double
_term(Assembly *as, const char **p)
{
	double value = _primary(as, p);

	for (;;) {
		if (_take(p, '*')) {
			value *= _primary(as, p);
		} else if (_take(p, '/')) {
			const double by = _primary(as, p);

			if (by == 0) {
				_fail(as, "a division by 0");
			}
			value /= by;
		} else {
			return value;
		}
	}
}

static double
_expression(Assembly *as, const char **p)
{
	double value = _term(as, p);

	for (;;) {
		if (_take(p, '+')) {
			value += _term(as, p);
		} else if (_take(p, '-')) {
			value -= _term(as, p);
		} else {
			return value;
		}
	}
}

static uint32_t
_integer(Assembly *as, double value, uint32_t most, const char *what)
{
	/* Asked this way round, what is no number at all is refused too. */
	if (!((value >= 0) && (value <= most) && (value == floor(value)))) {
		_fail(as, "%s is a whole number from 0 to %u", what, most);
	}
	return (uint32_t)value;
}

/* A coefficient's value in 4096ths, to the nearest. */
static int32_t
_coefficient(Assembly *as, double value)
{
	const double n = floor((value * SCSP_DSP_ISA_COEF_ONE) + 0.5);

	if (!((n >= -SCSP_DSP_ISA_COEF_ONE) && (n <= (SCSP_DSP_ISA_COEF_ONE - 1)))) {
		_fail(as, "%g is not a coefficient: from -1 to 4095/4096 (COEF has 13 bits, ST-077-R2 p. 31)", value);
	}
	return (int32_t)n;
}

/* A new word of COEF or MADRS. A named one is its own, so that the program may change it; numbers of the same value
 * share one. */
static uint32_t
_slot(Assembly *as, ScspDspSlot *slots, uint32_t *count, uint32_t most, int32_t value, const char *name,
    const char *what)
{
	if (name == NULL) {
		for (uint32_t i = 0; i < *count; i++) {
			if ((slots[i].name[0] == '\0') && (slots[i].value == value)) {
				return i;
			}
		}
	}
	if (*count == most) {
		_fail(as, "more than %u %s", most, what);
	}
	slots[*count].value = value;
	snprintf(slots[*count].name, sizeof(slots[*count].name), "%s", (name != NULL) ? name : "");
	return (*count)++;
}

/* The slot of an operand: a declared name's, or one for the value written. */
static uint32_t
_operand_slot(Assembly *as, const char **p, SymbolKind kind)
{
	const char *s = _skip(*p);
	char name[SCSP_DSP_NAME_MAX + 1];
	const char *after = s;

	if (_name_take(as, &after, name)) {
		const Symbol *symbol = _symbol_find(as, name);
		const char next = *_skip(after);

		/* A coefficient's name is its slot when it isn't multiplied or divided: what is added after it is B.
		 * An address's is when it stands alone: "delay + 1" is a value. */
		if ((symbol != NULL) && (symbol->kind == kind) && ((kind == SYMBOL_COEF) ?
		    ((next != '*') && (next != '/')) : ((next == '\0') || (next == ']') || (next == ',')))) {
			*p = after;
			return symbol->slot;
		}
	}

	/* A coefficient takes no sum: what follows it, "+" or "-", is B's. */
	const double value = (kind == SYMBOL_COEF) ? _term(as, p) : _expression(as, p);
	ScspDspProgram * const program = as->program;

	if (kind == SYMBOL_COEF) {
		return _slot(as, program->coefs, &program->coef_count, SCSP_DSP_ISA_COEFS, _coefficient(as, value),
		    NULL, "coefficients (COEF, ST-077-R2 p. 31)");
	}
	return _slot(as, program->addresses, &program->address_count, SCSP_DSP_ISA_ADDRESSES,
	    (int32_t)_integer(as, value, ADDRESS_MAX, "an address"), NULL, "addresses (MADRS, ST-077-R2 p. 31)");
}

static void
_set(Assembly *as, Step *step, uint32_t field, uint32_t value)
{
	const uint32_t bit = 1UL << field;

	if (((step->set & bit) != 0) && (step->value[field] != value)) {
		_fail(as, "two uses of one field in a step: %s is %u and %u", _fields[field].name, step->value[field],
		    value);
	}
	step->set |= bit;
	step->value[field] = (uint16_t)value;
}

/* name, then a number after it or in brackets: mems0, mems[n]. Returns the number, or -1 with *p as it was. */
static int
_numbered(Assembly *as, const char **p, const char *kind, uint32_t most)
{
	const char *s = _skip(*p);
	const size_t n = strlen(kind);

	if (strncmp(s, kind, n) != 0) {
		return -1;
	}
	s += n;
	if (isdigit((unsigned char)*s)) {
		char *end;
		const unsigned long value = strtoul(s, &end, 10);

		if (_name_char(*end)) {
			return -1;
		}
		if (value >= most) {
			_fail(as, "there is no %s%lu: %s is 0 to %u", kind, value, kind, most - 1);
		}
		*p = end;
		return (int)value;
	}
	if (!_take(&s, '[')) {
		return -1;
	}
	const uint32_t value = _integer(as, _expression(as, &s), most - 1, kind);

	_expect(as, &s, ']');
	*p = s;
	return (int)value;
}

static int
_word_is(const char **p, const char *word)
{
	const char *s = _skip(*p);
	const size_t n = strlen(word);

	if ((strncmp(s, word, n) != 0) || _name_char(s[n])) {
		return 0;
	}
	*p = s + n;
	return 1;
}

/* INPUTS: the word of IRA for what is named, or -1. */
static int
_input(Assembly *as, const char **p)
{
	int n;

	if ((n = _numbered(as, p, "mems", SCSP_DSP_ISA_MEMS)) >= 0) {
		return n;
	}
	if ((n = _numbered(as, p, "mixs", SCSP_DSP_ISA_MIXS)) >= 0) {
		return SCSP_DSP_ISA_IRA_MIXS + n;
	}
	if ((n = _numbered(as, p, "exts", SCSP_DSP_ISA_EXTS)) >= 0) {
		return SCSP_DSP_ISA_IRA_EXTS + n;
	}
	if (_word_is(p, "held")) {
		return SCSP_DSP_ISA_IRA_HELD;
	}
	return -1;
}

static void
_ira_set(Assembly *as, Step *step, int ira)
{
	_set(as, step, FIELD_IRA, (uint32_t)ira);
	if (ira == SCSP_DSP_ISA_IRA_HELD) {
		step->said |= SAID_HELD;
	}
}

static int
_temp(Assembly *as, const char **p)
{
	const char *s = _skip(*p);

	if (!_word_is(&s, "temp") || !_take(&s, '[')) {
		return -1;
	}
	const uint32_t n = _integer(as, _expression(as, &s), SCSP_DSP_ISA_TEMPS - 1, "a TEMP word");

	_expect(as, &s, ']');
	*p = s;
	return (int)n;
}

/* "out", "out * 2", "out wrap", "out * 2 wrap": the shifter's output, as the step's shifter leaves it. */
static int
_shifter_take(Assembly *as, const char **p, Step *step)
{
	if (!_word_is(p, "out")) {
		return 0;
	}

	uint32_t shift = SCSP_DSP_ISA_SHIFT_SATURATE;

	if (_take(p, '*')) {
		if (_primary(as, p) != 2) {
			_fail(as, "the shifter doubles or not: out, or out * 2");
		}
		shift = SCSP_DSP_ISA_SHIFT_DOUBLE;
	}
	if (_word_is(p, "wrap")) {
		shift = (shift == SCSP_DSP_ISA_SHIFT_DOUBLE) ? SCSP_DSP_ISA_SHIFT_DOUBLE_WRAP : SCSP_DSP_ISA_SHIFT_WRAP;
	}
	_set(as, step, FIELD_SHIFT, shift);
	return 1;
}

/* acc = X * Y [+ B | - B] */
static void
_product(Assembly *as, const char **p, Step *step)
{
	if ((step->said & SAID_PRODUCT) != 0) {
		_fail(as, "two uses of one field in a step: a step has one product and sum");
	}
	step->said |= SAID_PRODUCT;

	int temp = _temp(as, p);

	if (temp >= 0) {
		_set(as, step, FIELD_XSEL, 0);
		_set(as, step, FIELD_TRA, (uint32_t)temp);
	} else {
		const int ira = _input(as, p);

		if (ira < 0) {
			_fail(as, "X is temp[n] or what INPUTS is (memsN, mixsN, extsN, held), at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_XSEL, 1);
		_ira_set(as, step, ira);
	}
	if (!_take(p, '*')) {
		_fail(as, "'*' expected after X: acc = X * Y + B");
	}

	if (_word_is(p, "frc")) {
		_set(as, step, FIELD_YSEL, SCSP_DSP_ISA_YSEL_FRC);
	} else if (_word_is(p, "yreg_hi")) {
		_set(as, step, FIELD_YSEL, SCSP_DSP_ISA_YSEL_YREG_HIGH);
	} else if (_word_is(p, "yreg_lo")) {
		_set(as, step, FIELD_YSEL, SCSP_DSP_ISA_YSEL_YREG_LOW);
	} else {
		_set(as, step, FIELD_YSEL, SCSP_DSP_ISA_YSEL_COEF);
		_set(as, step, FIELD_CRA, _operand_slot(as, p, SYMBOL_COEF));
	}

	const int minus = _take(p, '-');

	if (!minus && !_take(p, '+')) {
		_set(as, step, FIELD_ZERO, 1);
		return;
	}
	if (_word_is(p, "acc")) {
		_set(as, step, FIELD_BSEL, 1);
	} else if ((temp = _temp(as, p)) >= 0) {
		_set(as, step, FIELD_BSEL, 0);
		_set(as, step, FIELD_TRA, (uint32_t)temp);
	} else {
		_fail(as, "B is acc or temp[n] (the same word as X's, if X is one), at '%s'", _skip(*p));
	}
	if (minus) {
		_set(as, step, FIELD_NEGB, 1);
	}
}

/* What an access to sound RAM has after its address. */
static void
_access_flags(Assembly *as, const char **p, Step *step)
{
	for (;;) {
		if (_word_is(p, "nofl")) {
			_set(as, step, FIELD_NOFL, 1);
		} else if (_word_is(p, "next")) {
			_set(as, step, FIELD_NXADR, 1);
		} else if (_word_is(p, "adr")) {
			_set(as, step, FIELD_ADREB, 1);
		} else {
			return;
		}
	}
}

/* ring[A] or table[A]: the address's slot, and TABLE for the second. 0 when it is neither. */
static int
_memory_operand(Assembly *as, const char **p, Step *step)
{
	int table;

	const char *s = _skip(*p);

	if (_word_is(&s, "ring")) {
		table = 0;
	} else if (_word_is(&s, "table")) {
		table = 1;
	} else {
		return 0;
	}
	/* Without a bracket, "table" is the field. */
	if (*_skip(s) != '[') {
		return 0;
	}
	*p = s;
	_expect(as, p, '[');
	_set(as, step, FIELD_MASA, _operand_slot(as, p, SYMBOL_ADDRESS));
	_expect(as, p, ']');
	if (table) {
		_set(as, step, FIELD_TABLE, 1);
	} else {
		/* Said, so that the other access of the same step saying table is a clash. */
		_set(as, step, FIELD_TABLE, 0);
	}
	return 1;
}

/* A field by its name: "name", or "name=value". */
static int
_field_item(Assembly *as, const char **p, Step *step)
{
	const char *s = _skip(*p);
	char name[SCSP_DSP_NAME_MAX + 1];
	uint32_t field;

	if (!_name_take(as, &s, name)) {
		return 0;
	}

	/* coef and address name the slot, not its index. */
	if ((strcmp(name, "coef") == 0) || (strcmp(name, "address") == 0)) {
		const int coef = (name[0] == 'c');

		_expect(as, &s, '=');
		_set(as, step, coef ? FIELD_CRA : FIELD_MASA,
		    _operand_slot(as, &s, coef ? SYMBOL_COEF : SYMBOL_ADDRESS));
		*p = s;
		return 1;
	}
	for (field = 0; field < FIELD_COUNT; field++) {
		if (strcmp(name, _fields[field].name) == 0) {
			break;
		}
	}
	if (field == FIELD_COUNT) {
		return 0;
	}

	uint32_t value = 1;

	if (_take(&s, '=')) {
		const char *named = s;
		int ira;

		if ((field == FIELD_IRA) && ((ira = _input(as, &named)) >= 0)) {
			value = (uint32_t)ira;
			s = named;
		} else {
			value = _integer(as, _expression(as, &s), (1U << _fields[field].width) - 1, name);
		}
	} else if (_fields[field].width != 1) {
		_fail(as, "%s takes a value: %s=n", name, name);
	}
	if (field == FIELD_IRA) {
		_ira_set(as, step, (int)value);
	} else {
		_set(as, step, field, value);
	}
	if (field == FIELD_MRT) {
		step->said |= value ? SAID_READ : 0;
	}
	if (field == FIELD_MWT) {
		step->said |= value ? SAID_WRITE : 0;
	}
	*p = s;
	return 1;
}

/* One item of a step's line. */
static void
_item(Assembly *as, const char **p, Step *step)
{
	const char *s = *p;
	int n;

	if (_word_is(p, "nop")) {
		return;
	}
	if (_word_is(p, "read")) {
		if ((step->said & (SAID_READ | SAID_WRITE)) != 0) {
			_fail(as, "two uses of one field in a step: a step makes one access to sound RAM");
		}
		if (!_memory_operand(as, p, step)) {
			_fail(as, "read ring[A] or read table[A], at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_MRT, 1);
		step->said |= SAID_READ;
		_access_flags(as, p, step);
		return;
	}
	if (_memory_operand(as, p, step)) {
		if ((step->said & (SAID_READ | SAID_WRITE)) != 0) {
			_fail(as, "two uses of one field in a step: a step makes one access to sound RAM");
		}
		_expect(as, p, '=');
		if (!_shifter_take(as, p, step)) {
			_fail(as, "a write takes the shifter's output: ring[A] = out, at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_MWT, 1);
		step->said |= SAID_WRITE;
		_access_flags(as, p, step);
		return;
	}
	if (_word_is(p, "acc")) {
		_expect(as, p, '=');
		_product(as, p, step);
		return;
	}
	if ((n = _temp(as, p)) >= 0) {
		_expect(as, p, '=');
		if (!_shifter_take(as, p, step)) {
			_fail(as, "TEMP takes the shifter's output: temp[n] = out, at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_TWT, 1);
		_set(as, step, FIELD_TWA, (uint32_t)n);
		return;
	}
	if ((n = _numbered(as, p, "efreg", SCSP_DSP_ISA_EFREGS)) >= 0) {
		_expect(as, p, '=');
		if (!_shifter_take(as, p, step)) {
			_fail(as, "EFREG takes the shifter's output: efregN = out, at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_EWT, 1);
		_set(as, step, FIELD_EWA, (uint32_t)n);
		return;
	}
	if ((n = _numbered(as, p, "mems", SCSP_DSP_ISA_MEMS)) >= 0) {
		_expect(as, p, '=');
		if (!_word_is(p, "read")) {
			_fail(as, "MEMS takes what was read: mems%d = read", n);
		}
		_set(as, step, FIELD_IWT, 1);
		_set(as, step, FIELD_IWA, (uint32_t)n);
		return;
	}
	if (_word_is(p, "frc")) {
		_expect(as, p, '=');
		if (!_shifter_take(as, p, step)) {
			_fail(as, "FRC takes the shifter's output: frc = out, at '%s'", _skip(*p));
		}
		_set(as, step, FIELD_FRCL, 1);
		return;
	}
	if (_word_is(p, "yreg")) {
		_expect(as, p, '=');

		const int ira = _input(as, p);

		if (ira < 0) {
			_fail(as, "Y_REG takes INPUTS: yreg = memsN, mixsN, extsN or held, at '%s'", _skip(*p));
		}
		_ira_set(as, step, ira);
		_set(as, step, FIELD_YRL, 1);
		return;
	}
	if (_word_is(p, "adrs")) {
		_expect(as, p, '=');
		if (_shifter_take(as, p, step)) {
			if (step->value[FIELD_SHIFT] != SCSP_DSP_ISA_SHIFT_WRAP) {
				_fail(as, "ADRS takes the shifter's output only when the shifter is 'out wrap'");
			}
		} else {
			const int ira = _input(as, p);

			if (ira < 0) {
				_fail(as, "ADRS takes INPUTS (adrs = memsN, mixsN, extsN, held) or 'out wrap', at '%s'", _skip(*p));
			}
			_ira_set(as, step, ira);
			step->said |= SAID_ADDRESS_INPUT;
		}
		_set(as, step, FIELD_ADRL, 1);
		return;
	}
	if (_field_item(as, p, step)) {
		return;
	}
	_fail(as, "'%s' is no operation and no field", _skip(s));
}

/* The items of a step's line, apart by commas. A line that ends in one leaves the step open: the next step's line is
 * more of the same step, so that a macro's last writes share their step with what comes after it. */
static void
_step_line(Assembly *as, const char *text, int line)
{
	const int more = as->step_open;

	if (!more && (as->step_count == SCSP_DSP_ISA_STEPS)) {
		_fail(as, "more than %d steps (MPRO, ST-077-R2 p. 32)", SCSP_DSP_ISA_STEPS);
	}
	if (!more) {
		as->step_count++;
	}

	const uint32_t t = as->step_count - 1;
	Step * const step = &as->steps[t];
	char * const kept = as->program->texts[t];
	const char *p = text;

	if (!more) {
		memset(step, 0, sizeof(*step));
		step->line = line;
		as->program->lines[t] = line;
		snprintf(kept, SCSP_DSP_LINE_MAX, "%s", text);
	} else {
		const size_t n = strlen(kept);

		snprintf(kept + n, SCSP_DSP_LINE_MAX - n, " %s", text);
	}
	snprintf(step->context, sizeof(step->context), "%s", as->context);

	as->step_open = 0;
	for (;;) {
		_item(as, &p, step);
		if (!_take(&p, ',')) {
			break;
		}
		if (*_skip(p) == '\0') {
			as->step_open = 1;
			return;
		}
	}
	if (*_skip(p) != '\0') {
		_fail(as, "',' or the end of the line expected at '%s'", _skip(p));
	}
}

static int
_reserved_name(const char *name)
{
	for (uint32_t i = 0; i < (sizeof(_reserved) / sizeof(_reserved[0])); i++) {
		if (strcmp(name, _reserved[i]) == 0) {
			return 1;
		}
	}
	for (uint32_t i = 0; i < FIELD_COUNT; i++) {
		if (strcmp(name, _fields[i].name) == 0) {
			return 1;
		}
	}
	/* The numbered ones: mems0, mixs1, exts0, efreg2. */
	for (uint32_t i = 0; i < (sizeof(_reserved) / sizeof(_reserved[0])); i++) {
		const size_t n = strlen(_reserved[i]);

		if ((strncmp(name, _reserved[i], n) == 0) && (name[n] != '\0') &&
		    (strspn(name + n, "0123456789") == strlen(name + n))) {
			return 1;
		}
	}
	return 0;
}

static Symbol *
_symbol_new(Assembly *as, const char *name, SymbolKind kind)
{
	if (_reserved_name(name)) {
		_fail(as, "'%s' is a word of the language", name);
	}
	if (_symbol_find(as, name) != NULL) {
		_fail(as, "'%s' is defined twice", name);
	}
	if (as->symbol_count == SYMBOLS_MAX) {
		_fail(as, "more than %d names", SYMBOLS_MAX);
	}

	Symbol * const symbol = &as->symbols[as->symbol_count++];

	snprintf(symbol->name, sizeof(symbol->name), "%s", name);
	symbol->kind = kind;
	symbol->value = 0;
	symbol->slot = 0;
	return symbol;
}

static const char *
_end_of_line(Assembly *as, const char *p)
{
	if (*_skip(p) != '\0') {
		_fail(as, "the end of the line expected at '%s'", _skip(p));
	}
	return p;
}

/* A .keeps: what a program takes from before, another program's or the CPU's. */
static void
_keeps(Assembly *as, const char *p)
{
	do {
		int n;

		if ((n = _numbered(as, &p, "mems", SCSP_DSP_ISA_MEMS)) >= 0) {
			as->mems_kept |= 1UL << n;
		} else if (_word_is(&p, "frc")) {
			as->frc_kept = 1;
		} else if (_word_is(&p, "yreg")) {
			as->yreg_kept = 1;
		} else if (_word_is(&p, "adrs")) {
			as->adrs_kept = 1;
		} else {
			_fail(as, ".keeps takes memsN, frc, yreg or adrs, at '%s'", _skip(p));
		}
	} while (_take(&p, ','));
	_end_of_line(as, p);
}

/* A directive, or "name = value". Returns 0 for a step's line. */
static int
_statement(Assembly *as, const char *text)
{
	const char *p = _skip(text);
	char name[SCSP_DSP_NAME_MAX + 1];

	if (*p == '.') {
		p++;
		if (!_name_take(as, &p, name)) {
			_fail(as, "a directive expected");
		}
		if ((strcmp(name, "coef") == 0) || (strcmp(name, "address") == 0)) {
			const int coef = (name[0] == 'c');

			if (!_name_take(as, &p, name)) {
				_fail(as, ".%s name = value", coef ? "coef" : "address");
			}
			_expect(as, &p, '=');

			const double value = _expression(as, &p);
			Symbol * const symbol = _symbol_new(as, name, coef ? SYMBOL_COEF : SYMBOL_ADDRESS);
			ScspDspProgram * const program = as->program;

			_end_of_line(as, p);
			symbol->value = value;
			symbol->slot = coef ?
			    _slot(as, program->coefs, &program->coef_count, SCSP_DSP_ISA_COEFS,
			        _coefficient(as, value), name, "coefficients (COEF, ST-077-R2 p. 31)") :
			    _slot(as, program->addresses, &program->address_count, SCSP_DSP_ISA_ADDRESSES,
			        (int32_t)_integer(as, value, ADDRESS_MAX, "an address"), name,
			        "addresses (MADRS, ST-077-R2 p. 31)");
			return 1;
		}
		if (strcmp(name, "keeps") == 0) {
			_keeps(as, p);
			return 1;
		}
		if (strcmp(name, "ring") == 0) {
			const uint32_t words = _integer(as, _expression(as, &p),
			    SCSP_DSP_ISA_RING_WORDS << SCSP_DSP_ISA_RBL_MAX, "the ring's words");

			_end_of_line(as, p);
			if ((words != 8192) && (words != 16384) && (words != 32768) && (words != 65536)) {
				_fail(as, "a ring is 8192, 16384, 32768 or 65536 words (RBL, ST-077-R2 p. 28)");
			}
			as->ring_words_asked = words;
			return 1;
		}
		_fail(as, "there is no directive .%s", name);
	}

	const char *after = p;

	if (_name_take(as, &after, name) && !_reserved_name(name) && (*_skip(after) == '=')) {
		after = _skip(after) + 1;

		const double value = _expression(as, &after);

		_end_of_line(as, after);
		_symbol_new(as, name, SYMBOL_NUMBER)->value = value;
		return 1;
	}
	return 0;
}

static Macro *
_macro_find(Assembly *as, const char *name)
{
	for (uint32_t i = 0; i < as->macro_count; i++) {
		if (strcmp(as->macros[i].name, name) == 0) {
			return &as->macros[i];
		}
	}
	return NULL;
}

/* text with each \param replaced by its argument. */
static void
_substitute(Assembly *as, const char *text, const Macro *macro, char args[PARAMS_MAX][SCSP_DSP_LINE_MAX], char *out,
    size_t size)
{
	size_t n = 0;

	while (*text != '\0') {
		const char *put = text;
		size_t length = 1;

		if (*text == '\\') {
			const char *s = text + 1;
			size_t found = 0;

			while (_name_char(s[found])) {
				found++;
			}

			uint32_t i;

			for (i = 0; i < macro->param_count; i++) {
				if ((strlen(macro->params[i]) == found) && (strncmp(macro->params[i], s, found) == 0)) {
					break;
				}
			}
			if (i == macro->param_count) {
				_fail(as, "'\\%.*s' is no parameter of the macro %s", (int)found, s, macro->name);
			}
			put = args[i];
			length = strlen(args[i]);
			text = s + found;
		} else {
			text++;
		}
		if ((n + length) >= size) {
			_fail(as, "the line is longer than %u characters", (unsigned)(size - 1));
		}
		memcpy(out + n, put, length);
		n += length;
	}
	out[n] = '\0';
}

/* The arguments of a macro's call, apart by commas outside brackets. */
static uint32_t
_arguments(Assembly *as, const char *p, char args[PARAMS_MAX][SCSP_DSP_LINE_MAX])
{
	uint32_t count = 0;

	p = _skip(p);
	while (*p != '\0') {
		int depth = 0;
		size_t n = 0;

		if (count == PARAMS_MAX) {
			_fail(as, "more than %d arguments", PARAMS_MAX);
		}
		p = _skip(p);
		while ((*p != '\0') && ((*p != ',') || (depth != 0))) {
			depth += ((*p == '(') || (*p == '[')) - ((*p == ')') || (*p == ']'));
			args[count][n++] = *p++;
		}
		while ((n != 0) && ((args[count][n - 1] == ' ') || (args[count][n - 1] == '\t'))) {
			n--;
		}
		args[count][n] = '\0';
		count++;
		if (*p == ',') {
			p++;
		}
	}
	return count;
}

static void _line(Assembly *as, const char *text, int line, uint32_t depth);

static void
_macro_call(Assembly *as, const Macro *macro, const char *p, int line, uint32_t depth)
{
	if (depth == DEPTH_MAX) {
		_fail(as, "macros call one another more than %d deep", DEPTH_MAX);
	}

	char (*args)[SCSP_DSP_LINE_MAX] = malloc(sizeof(char[PARAMS_MAX][SCSP_DSP_LINE_MAX]));
	char *expanded = malloc(SCSP_DSP_LINE_MAX);
	char context[CONTEXT_MAX];

	if ((args == NULL) || (expanded == NULL)) {
		_fail(as, "out of memory");
	}

	const uint32_t count = _arguments(as, p, args);

	if (count != macro->param_count) {
		_fail(as, "%s takes %u arguments, not %u", macro->name, macro->param_count, count);
	}
	snprintf(context, sizeof(context), "%s", as->context);
	for (uint32_t i = macro->first; i < macro->end; i++) {
		snprintf(as->context, sizeof(as->context), "%s:%u (in %s, from line %d)", as->source_name, i + 1,
		    macro->name, line);
		_substitute(as, as->lines[i], macro, args, expanded, SCSP_DSP_LINE_MAX);
		_line(as, expanded, line, depth + 1);
	}
	snprintf(as->context, sizeof(as->context), "%s", context);
	free(args);
	free(expanded);
}

static void
_line(Assembly *as, const char *text, int line, uint32_t depth)
{
	const char *p = _skip(text);
	char name[SCSP_DSP_NAME_MAX + 1];

	if (*p == '\0') {
		return;
	}
	if (_statement(as, p)) {
		return;
	}

	const char *after = p;

	if (_name_take(as, &after, name)) {
		const Macro *macro = _macro_find(as, name);

		if (macro != NULL) {
			_macro_call(as, macro, after, line, depth);
			return;
		}
	}
	_step_line(as, p, line);
}

/* A ".macro name params" at line i: its lines go to the macro, and the index of its .endm is returned. */
static uint32_t
_macro_define(Assembly *as, uint32_t i, const char *p)
{
	Macro macro;

	memset(&macro, 0, sizeof(macro));
	if (!_name_take(as, &p, macro.name)) {
		_fail(as, ".macro name parameters");
	}
	if (_reserved_name(macro.name) || (_macro_find(as, macro.name) != NULL)) {
		_fail(as, "'%s' can't name a macro: it is a word of the language or another macro", macro.name);
	}
	if (*_skip(p) != '\0') {
		do {
			if ((macro.param_count == PARAMS_MAX) || !_name_take(as, &p, macro.params[macro.param_count])) {
				_fail(as, ".macro's parameters are names apart by commas, %d at most", PARAMS_MAX);
			}
			macro.param_count++;
		} while (_take(&p, ','));
	}
	_end_of_line(as, p);
	macro.first = i + 1;
	for (uint32_t k = i + 1; k < as->line_count; k++) {
		const char *s = _skip(as->lines[k]);

		if (_word_is(&s, ".macro")) {
			snprintf(as->context, sizeof(as->context), "%s:%u", as->source_name, k + 1);
			_fail(as, "a .macro inside a .macro");
		}
		if (_word_is(&s, ".endm")) {
			macro.end = k;
			if (as->macro_count == MACROS_MAX) {
				_fail(as, "more than %d macros", MACROS_MAX);
			}
			as->macros[as->macro_count++] = macro;
			return k;
		}
	}
	_fail(as, ".macro %s has no .endm", macro.name);
}

/* The source, in lines, their comments cut. */
static void
_lines_cut(Assembly *as, const char *source)
{
	const size_t size = strlen(source) + 1;

	as->copy = malloc(size);
	if (as->copy == NULL) {
		_fail(as, "out of memory");
	}
	memcpy(as->copy, source, size);

	char *p = as->copy;

	while (*p != '\0') {
		if (as->line_count == LINES_MAX) {
			_fail(as, "more than %d lines", LINES_MAX);
		}
		as->lines[as->line_count++] = p;

		char *end = strchr(p, '\n');
		char *next = (end != NULL) ? end + 1 : p + strlen(p);

		if (end != NULL) {
			*end = '\0';
		}

		char *comment = strchr(p, ';');

		if (comment != NULL) {
			*comment = '\0';
		}

		size_t n = strlen(p);

		while ((n != 0) && isspace((unsigned char)p[n - 1])) {
			p[--n] = '\0';
		}
		if (n >= SCSP_DSP_LINE_MAX) {
			snprintf(as->context, sizeof(as->context), "%s:%u", as->source_name, as->line_count);
			_fail(as, "the line is longer than %d characters", SCSP_DSP_LINE_MAX - 1);
		}
		p = next;
	}
}

static uint32_t
_field(const Step *step, uint32_t field)
{
	return step->value[field];
}

/* The clashes and the memories' timing: what one step can't tell. */
static void
_check(Assembly *as)
{
	int mems_written[SCSP_DSP_ISA_MEMS] = { 0 };
	int frc_loaded = 0, yreg_loaded = 0, adrs_loaded = 0;

	for (uint32_t t = 0; t < as->step_count; t++) {
		const Step * const step = &as->steps[t];

		if (_field(step, FIELD_IWT)) {
			mems_written[_field(step, FIELD_IWA)] = 1;
		}
		frc_loaded |= _field(step, FIELD_FRCL);
		yreg_loaded |= _field(step, FIELD_YRL);
		adrs_loaded |= _field(step, FIELD_ADRL);
	}

	/* What is taken before anything is there, first: it names the step that is early. */
	for (uint32_t t = 0; t < as->step_count; t++) {
		uint32_t r = 0;

		if (!_field(&as->steps[t], FIELD_IWT)) {
			continue;
		}
		while (((r + 2) <= t) && !_field(&as->steps[r], FIELD_MRT)) {
			r++;
		}
		if ((r + 2) > t) {
			_context_step(as, t);
			_fail(as, "step %u takes what was read, and nothing is there yet: what a step reads is there two "
			    "steps later", t);
		}
	}

	for (uint32_t t = 0; t < as->step_count; t++) {
		const Step * const step = &as->steps[t];
		const int read = _field(step, FIELD_MRT), write = _field(step, FIELD_MWT);
		const int ysel = _field(step, FIELD_YSEL), shift = _field(step, FIELD_SHIFT);
		const int ira = _field(step, FIELD_IRA);
		const int ira_said = (step->set & (1UL << FIELD_IRA)) != 0;
		/* The product is written by "acc =", or by fields that say what goes into it. */
		const int product = ((step->said & SAID_PRODUCT) != 0) ||
		    ((step->set & ((1UL << FIELD_XSEL) | (1UL << FIELD_YSEL) | (1UL << FIELD_ZERO) |
		    (1UL << FIELD_BSEL) | (1UL << FIELD_CRA))) != 0);
		const int uses_inputs = _field(step, FIELD_XSEL) || _field(step, FIELD_YRL) ||
		    (_field(step, FIELD_ADRL) && (shift != SCSP_DSP_ISA_SHIFT_WRAP));
		const int uses_sft = _field(step, FIELD_EWT) || _field(step, FIELD_TWT) || write ||
		    _field(step, FIELD_FRCL) || _field(step, FIELD_BSEL) ||
		    (_field(step, FIELD_ADRL) && (shift == SCSP_DSP_ISA_SHIFT_WRAP));

		_context_step(as, t);
		if (read && write) {
			_fail(as, "two uses of one field in step %u: a step makes one access to sound RAM", t);
		}
		if ((read || write) && ((t & 1) == 0)) {
			_fail(as, "step %u reaches sound RAM: only an odd step does (the DSP has 64 accesses for its 128 "
			    "steps, ST-077-R2 p. 21; which of each two isn't said, and Janus's programs take the odd one)", t);
		}
		if (!read && !write && (_field(step, FIELD_NOFL) || _field(step, FIELD_NXADR) ||
		    _field(step, FIELD_ADREB) || _field(step, FIELD_TABLE) ||
		    ((step->set & (1UL << FIELD_MASA)) != 0))) {
			_fail(as, "step %u says how an access to sound RAM goes and makes none", t);
		}
		if (uses_inputs) {
			if (!ira_said) {
				_fail(as, "step %u uses INPUTS and doesn't say which: IRA 0 is MEMS 0", t);
			}
			if (ira >= SCSP_DSP_ISA_IRA_HELD) {
				const Step * const before = (t != 0) ? &as->steps[t - 1] : NULL;

				if ((before == NULL) || ((before->set & (1UL << FIELD_IRA)) == 0)) {
					_fail(as, "step %u takes INPUTS as it was: the step before names none, so it holds MEMS 0", t);
				}
			}
		}
		if (ira_said && (ira < SCSP_DSP_ISA_MEMS) && uses_inputs && !mems_written[ira] &&
		    ((as->mems_kept & (1UL << ira)) == 0)) {
			_fail(as, "step %u reads MEMS %d, which no step writes (\"mems%d = read\"); if another program or the "
			    "CPU leaves it, say .keeps mems%d", t, ira, ira, ira);
		}
		if (uses_sft) {
			const Step * const before = (t != 0) ? &as->steps[t - 1] : NULL;
			const int meant = (before != NULL) && (((before->said & SAID_PRODUCT) != 0) ||
			    ((before->set & ((1UL << FIELD_XSEL) | (1UL << FIELD_YSEL) | (1UL << FIELD_ZERO) |
			    (1UL << FIELD_BSEL) | (1UL << FIELD_CRA))) != 0));

			if (!meant) {
				_fail(as, "step %u takes what the step before computed, and %s", t,
				    (before == NULL) ? "there is none: step 0 is after the program's last step" :
				    "that one computes nothing: its SFT is TEMP 0 times FRC plus TEMP 0");
			}
		}
		if (product && (ysel == SCSP_DSP_ISA_YSEL_FRC) && !frc_loaded && !as->frc_kept) {
			_fail(as, "step %u multiplies by FRC, which no step loads (\"frc = out\"); .keeps frc if it is "
			    "from before", t);
		}
		if (product && ((ysel == SCSP_DSP_ISA_YSEL_YREG_HIGH) || (ysel == SCSP_DSP_ISA_YSEL_YREG_LOW)) &&
		    !yreg_loaded && !as->yreg_kept) {
			_fail(as, "step %u multiplies by Y_REG, which no step loads (\"yreg = ...\"); .keeps yreg if it is "
			    "from before", t);
		}
		if ((read || write) && _field(step, FIELD_ADREB) && !adrs_loaded && !as->adrs_kept) {
			_fail(as, "step %u adds ADRS to the address, and no step loads it (\"adrs = ...\"); .keeps adrs if "
			    "it is from before", t);
		}
		if (((step->set & (1UL << FIELD_CRA)) != 0) && (_field(step, FIELD_CRA) >= as->program->coef_count)) {
			_fail(as, "step %u: there is no coefficient %u, the program has %u", t, _field(step, FIELD_CRA),
			    as->program->coef_count);
		}
		if (((step->set & (1UL << FIELD_MASA)) != 0) && (_field(step, FIELD_MASA) >= as->program->address_count)) {
			_fail(as, "step %u: there is no address %u, the program has %u", t, _field(step, FIELD_MASA),
			    as->program->address_count);
		}
		if ((step->said & SAID_ADDRESS_INPUT) && (shift == SCSP_DSP_ISA_SHIFT_WRAP)) {
			_fail(as, "step %u: with the shifter 'out wrap' ADRS takes its output and not INPUTS", t);
		}

		/* A read's word is there two steps later, and stays until the next read's is. */
		if (read) {
			uint32_t next = t + 1;

			while ((next < as->step_count) && !_field(&as->steps[next], FIELD_MRT)) {
				next++;
			}

			uint32_t take = t + 2;

			while ((take < as->step_count) && (take <= (next + 1)) && !_field(&as->steps[take], FIELD_IWT)) {
				take++;
			}
			if ((take >= as->step_count) || (take > (next + 1))) {
				_fail(as, "step %u reads sound RAM and no step takes it: what it reads is there two steps "
				    "later, \"memsN = read\"%s", t, (next < as->step_count) ? ", before the next read's word" : "");
			}
		}
	}
}

/* The ring's length for the addresses, and what is told besides. */
static void
_sizes(Assembly *as)
{
	ScspDspProgram * const program = as->program;
	uint32_t ring_most = 0;

	for (uint32_t t = 0; t < as->step_count; t++) {
		const Step * const step = &as->steps[t];

		if (!_field(step, FIELD_MRT) && !_field(step, FIELD_MWT)) {
			continue;
		}

		const uint32_t address = (uint32_t)program->addresses[_field(step, FIELD_MASA)].value +
		    _field(step, FIELD_NXADR);

		program->writes_memory |= _field(step, FIELD_MWT);
		program->ring_float |= _field(step, FIELD_MRT) && !_field(step, FIELD_NOFL) && !_field(step, FIELD_TABLE);
		program->adrs_used |= _field(step, FIELD_ADREB);
		if (_field(step, FIELD_TABLE)) {
			program->table_words = (address >= program->table_words) ? address + 1 : program->table_words;
		} else if (address > ring_most) {
			ring_most = address;
		}
	}

	uint32_t rbl = 0;

	while ((rbl < SCSP_DSP_ISA_RBL_MAX) && (ring_most >= (uint32_t)(SCSP_DSP_ISA_RING_WORDS << rbl))) {
		rbl++;
	}
	snprintf(as->context, sizeof(as->context), "%s", as->source_name);
	if (ring_most >= (uint32_t)(SCSP_DSP_ISA_RING_WORDS << rbl)) {
		_fail(as, "address %u of the ring: the longest ring is %u words (RBL 3)", ring_most,
		    SCSP_DSP_ISA_RING_WORDS << SCSP_DSP_ISA_RBL_MAX);
	}
	if (as->ring_words_asked != 0) {
		if (as->ring_words_asked <= ring_most) {
			_fail(as, ".ring %u is shorter than the addresses: one of the ring's is %u", as->ring_words_asked,
			    ring_most);
		}
		while ((uint32_t)(SCSP_DSP_ISA_RING_WORDS << rbl) < as->ring_words_asked) {
			rbl++;
		}
	}
	program->rbl = rbl;
	program->ring_words = SCSP_DSP_ISA_RING_WORDS << rbl;
}

static void
_encode(Assembly *as)
{
	ScspDspProgram * const program = as->program;

	for (uint32_t t = 0; t < as->step_count; t++) {
		const Step * const step = &as->steps[t];

		for (uint32_t f = 0; f < FIELD_COUNT; f++) {
			program->words[(t * SCSP_DSP_ISA_STEP_WORDS) + _fields[f].word] |=
			    (uint16_t)(step->value[f] << _fields[f].bit);
		}
	}
	program->step_count = as->step_count;
}

int
scsp_dsp_assemble(const char *source, const char *name, ScspDspProgram *program, char *message, size_t size)
{
	Assembly * const as = calloc(1, sizeof(*as));
	int result = -1;

	memset(program, 0, sizeof(*program));
	if (as == NULL) {
		snprintf(message, size, "%s: out of memory", name);
		return -1;
	}
	as->source_name = name;
	as->program = program;
	as->message = message;
	as->message_size = size;
	snprintf(as->context, sizeof(as->context), "%s", name);

	if (setjmp(as->fail) == 0) {
		_lines_cut(as, source);
		for (uint32_t i = 0; i < as->line_count; i++) {
			const char *p = _skip(as->lines[i]);

			snprintf(as->context, sizeof(as->context), "%s:%u", name, i + 1);
			if (_word_is(&p, ".macro")) {
				i = _macro_define(as, i, p);
				continue;
			}
			if (_word_is(&p, ".endm")) {
				_fail(as, ".endm without .macro");
			}
			_line(as, as->lines[i], (int)i + 1, 0);
		}
		snprintf(as->context, sizeof(as->context), "%s", name);
		if (as->step_count == 0) {
			_fail(as, "no step");
		}
		_check(as);
		_sizes(as);
		_encode(as);
		result = 0;
	}
	free(as->copy);
	free(as);
	return result;
}
