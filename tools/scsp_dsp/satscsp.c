/**
 *    Name:         satscsp.c
 *    Description:  The SCSP DSP's assembler (#1240): a program into the C a Saturn program compiles in, the parts of
 *                  scsp_dsp_program_t (scsp/dsp.h), or into a listing. The assembler is scsp_dsp_asm.c; README.md has
 *                  the language. The SCU's DSP is another chip, and satdsp's.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satscsp asm <input.scsp> <output.c> <output.h> <symbol>
 *               const uint16_t <symbol>_coef[], <symbol>_madrs[] and <symbol>_steps[], and in the header their counts,
 *               <SYMBOL>_RBL, <SYMBOL>_SOUND_RAM, the index of each named coefficient and address, and <SYMBOL>_PROGRAM,
 *               the initializer of a scsp_dsp_program_t; saturn_add_scsp_program runs it.
 *           satscsp list <input.scsp>       each step's words beside its source line, COEF, MADRS and the counts
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "scsp_dsp_asm.h"

/* The most a source may be, this tool's bound: a program is 128 steps. */
#define SOURCE_BYTES_MAX		(1024 * 1024)
#define MESSAGE_MAX			768
#define VALUES_PER_LINE			8
/* The longest symbol, as satdsp's. */
#define SYMBOL_MAX			256

static _Noreturn void
die_usage(void)
{
	fprintf(stderr,
		"usage: satscsp asm <input.scsp> <output.c> <output.h> <symbol>\n"
		"       satscsp list <input.scsp>\n");
	exit(2);
}

/* A path's last part: what the generated files and the messages name. */
static const char *
base_name(const char *path)
{
	const char *base = path;

	for (const char *p = path; *p; p++) {
		if ((*p == '/') || (*p == '\\')) {
			base = p + 1;
		}
	}
	return base;
}

/* Reads and assembles a source. Returns 0, or 1 with the error on stderr. */
static int
source_assemble(const char *path, ScspDspProgram *program)
{
	char message[MESSAGE_MAX];
	FILE *f = fopen(path, "rb");

	if (!f) {
		fprintf(stderr, "satscsp: %s: cannot read\n", path);
		return 1;
	}
	char *source = malloc(SOURCE_BYTES_MAX + 1);
	if (!source) {
		fprintf(stderr, "satscsp: out of memory\n");
		fclose(f);
		return 1;
	}
	const size_t size = fread(source, 1, SOURCE_BYTES_MAX + 1, f);
	fclose(f);
	if (size > SOURCE_BYTES_MAX) {
		fprintf(stderr, "satscsp: %s: larger than %d bytes\n", path, SOURCE_BYTES_MAX);
		free(source);
		return 1;
	}
	source[size] = '\0';
	/* A 0 inside the text would end the assembly early without a word. */
	if (strlen(source) != size) {
		fprintf(stderr, "satscsp: %s: not a text file\n", path);
		free(source);
		return 1;
	}
	const int result = scsp_dsp_assemble(source, base_name(path), program, message, sizeof(message));

	free(source);
	if (result != 0) {
		fprintf(stderr, "satscsp: %s\n", message);
		return 1;
	}
	return 0;
}

/* name as a C macro's: upper case, and whatever is not a letter or a digit an underscore. */
static void
macro_name(const char *name, char *out, size_t size)
{
	size_t n = 0;

	for (; *name && (n + 1) < size; name++) {
		const unsigned char c = (unsigned char)*name;
		out[n++] = isalnum(c) ? (char)toupper(c) : '_';
	}
	out[n] = '\0';
}

static int
is_c_identifier(const char *name)
{
	if (!(isalpha((unsigned char)name[0]) || (name[0] == '_'))) {
		return 0;
	}
	for (const char *p = name; *p; p++) {
		if (!(isalnum((unsigned char)*p) || (*p == '_'))) {
			return 0;
		}
	}
	return strlen(name) <= SYMBOL_MAX;
}

/* Two names that differ only in case would give the same macro. */
static int
slots_clash(const char *input, const ScspDspSlot *slots, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		char name[SCSP_DSP_NAME_MAX + 1], other[SCSP_DSP_NAME_MAX + 1];

		macro_name(slots[i].name, name, sizeof(name));
		for (uint32_t k = 0; k < i; k++) {
			macro_name(slots[k].name, other, sizeof(other));
			if ((name[0] != '\0') && (strcmp(name, other) == 0)) {
				fprintf(stderr, "satscsp: %s: '%s' and '%s' give the same C macro\n", base_name(input),
					slots[k].name, slots[i].name);
				return 1;
			}
		}
	}
	return 0;
}

static void
words_write(FILE *f, const uint16_t *words, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		const int first = ((i % VALUES_PER_LINE) == 0);
		const int last = (((i % VALUES_PER_LINE) == (VALUES_PER_LINE - 1)) || ((i + 1) == count));
		fprintf(f, "%s0x%04X%s%s", first ? "\t" : " ", words[i], ((i + 1) == count) ? "" : ",", last ? "\n" : "");
	}
}

/* COEF's words: the value in 4096ths at the word's top. */
static void
coef_words(const ScspDspProgram *program, uint16_t *words)
{
	for (uint32_t i = 0; i < program->coef_count; i++) {
		words[i] = (uint16_t)((uint32_t)program->coefs[i].value << SCSP_DSP_ISA_COEF_SHIFT);
	}
}

static void
madrs_words(const ScspDspProgram *program, uint16_t *words)
{
	for (uint32_t i = 0; i < program->address_count; i++) {
		words[i] = (uint16_t)program->addresses[i].value;
	}
}

static void
indices_write(FILE *f, const char *upper, const char *part, const ScspDspSlot *slots, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		if (slots[i].name[0] != '\0') {
			char name[SCSP_DSP_NAME_MAX + 1];

			macro_name(slots[i].name, name, sizeof(name));
			fprintf(f, "#define %s_%s_%s %lu\n", upper, part, name, (unsigned long)i);
		}
	}
}

static int
command_asm(const char *input, const char *output_c, const char *output_h, const char *symbol)
{
	static ScspDspProgram program;
	uint16_t coef[SCSP_DSP_ISA_COEFS], madrs[SCSP_DSP_ISA_ADDRESSES];
	char upper[SYMBOL_MAX + 1];

	if (!is_c_identifier(symbol)) {
		fprintf(stderr, "satscsp: '%s' is not a C identifier\n", symbol);
		return 2;
	}
	if (source_assemble(input, &program) != 0) {
		return 1;
	}
	if (slots_clash(input, program.coefs, program.coef_count) ||
	    slots_clash(input, program.addresses, program.address_count)) {
		return 1;
	}
	macro_name(symbol, upper, sizeof(upper));
	coef_words(&program, coef);
	madrs_words(&program, madrs);

	/* Binary mode, so the files are the same bytes on every platform. */
	FILE *fh = fopen(output_h, "wb");
	if (!fh) {
		fprintf(stderr, "satscsp: %s: cannot write\n", output_h);
		return 1;
	}
	fprintf(fh, "/* Generated by satscsp from %s: the build writes it again, do not edit. */\n", base_name(input));
	fprintf(fh, "#ifndef %s_SCSP_DSP_H\n#define %s_SCSP_DSP_H\n\n#include <stdint.h>\n\n", upper, upper);
	fprintf(fh, "/* The counts of scsp_dsp_program_t, and RBL: a ring of %lu words. */\n", (unsigned long)program.ring_words);
	fprintf(fh, "#define %s_COEFS %lu\n", upper, (unsigned long)program.coef_count);
	fprintf(fh, "#define %s_ADDRESSES %lu\n", upper, (unsigned long)program.address_count);
	fprintf(fh, "#define %s_STEPS %lu\n", upper, (unsigned long)program.step_count);
	fprintf(fh, "#define %s_RBL %lu\n", upper, (unsigned long)program.rbl);
	fprintf(fh, "/* Whether it writes sound RAM: then SCSP_DSP_RING_NONE won't do. */\n");
	fprintf(fh, "#define %s_SOUND_RAM %d\n", upper, program.writes_memory);
	fprintf(fh, "/* What the ring is cleared with: the float 0 for a program that reads it as floats. */\n");
	fprintf(fh, "#define %s_RING_SILENCE 0x%04X\n", upper, program.ring_float ? SCSP_DSP_ISA_SILENCE_FLOAT : 0);
	if (program.table_words != 0) {
		fprintf(fh, "/* The table accesses reach this many words from the ring's start. */\n");
		fprintf(fh, "#define %s_TABLE_WORDS %lu\n", upper, (unsigned long)program.table_words);
	}
	indices_write(fh, upper, "COEF", program.coefs, program.coef_count);
	indices_write(fh, upper, "ADDRESS", program.addresses, program.address_count);
	fprintf(fh, "\n/* A scsp_dsp_program_t's initializer. */\n");
	fprintf(fh, "#define %s_PROGRAM \\\n\t{ \\\n", upper);
	fprintf(fh, "\t\t.coef = %s%s, \\\n", program.coef_count ? symbol : "0", program.coef_count ? "_coef" : "");
	fprintf(fh, "\t\t.madrs = %s%s, \\\n", program.address_count ? symbol : "0", program.address_count ? "_madrs" : "");
	fprintf(fh, "\t\t.steps = %s_steps, \\\n", symbol);
	fprintf(fh, "\t\t.coef_count = %s_COEFS, \\\n\t\t.madrs_count = %s_ADDRESSES, \\\n", upper, upper);
	fprintf(fh, "\t\t.step_count = %s_STEPS, \\\n\t\t.rbl = %s_RBL, \\\n\t\t.ring_silence = %s_RING_SILENCE \\\n\t}\n\n",
		upper, upper, upper);
	if (program.coef_count != 0) {
		fprintf(fh, "extern const uint16_t %s_coef[%s_COEFS];\n", symbol, upper);
	}
	if (program.address_count != 0) {
		fprintf(fh, "extern const uint16_t %s_madrs[%s_ADDRESSES];\n", symbol, upper);
	}
	fprintf(fh, "extern const uint16_t %s_steps[%s_STEPS * %d];\n\n#endif\n", symbol, upper,
		SCSP_DSP_ISA_STEP_WORDS);
	if (fclose(fh) != 0) {
		fprintf(stderr, "satscsp: %s: cannot write\n", output_h);
		return 1;
	}

	FILE *fc = fopen(output_c, "wb");
	if (!fc) {
		fprintf(stderr, "satscsp: %s: cannot write\n", output_c);
		return 1;
	}
	fprintf(fc, "/* Generated by satscsp from %s: the build writes it again, do not edit. */\n", base_name(input));
	fprintf(fc, "#include \"%s\"\n", base_name(output_h));
	if (program.coef_count != 0) {
		fprintf(fc, "\nconst uint16_t %s_coef[%s_COEFS] = {\n", symbol, upper);
		words_write(fc, coef, program.coef_count);
		fprintf(fc, "};\n");
	}
	if (program.address_count != 0) {
		fprintf(fc, "\nconst uint16_t %s_madrs[%s_ADDRESSES] = {\n", symbol, upper);
		words_write(fc, madrs, program.address_count);
		fprintf(fc, "};\n");
	}
	fprintf(fc, "\nconst uint16_t %s_steps[%s_STEPS * %d] = {\n", symbol, upper, SCSP_DSP_ISA_STEP_WORDS);
	words_write(fc, program.words, program.step_count * SCSP_DSP_ISA_STEP_WORDS);
	fprintf(fc, "};\n");
	if (fclose(fc) != 0) {
		fprintf(stderr, "satscsp: %s: cannot write\n", output_c);
		return 1;
	}
	return 0;
}

static int
command_list(const char *input)
{
	static ScspDspProgram program;
	uint16_t coef[SCSP_DSP_ISA_COEFS];

	if (source_assemble(input, &program) != 0) {
		return 1;
	}
	coef_words(&program, coef);
	printf("step  MPRO                 line  source\n");
	for (uint32_t i = 0; i < program.step_count; i++) {
		const uint16_t *words = &program.words[i * SCSP_DSP_ISA_STEP_WORDS];

		printf("%4lu  %04X %04X %04X %04X  %4d  %s\n", (unsigned long)i, words[0], words[1], words[2], words[3],
			program.lines[i], program.texts[i]);
	}
	for (uint32_t i = 0; i < program.coef_count; i++) {
		printf("%s%4lu  %04X  %+.6f  %s\n", (i == 0) ? "COEF\n" : "", (unsigned long)i, coef[i],
			(double)program.coefs[i].value / SCSP_DSP_ISA_COEF_ONE, program.coefs[i].name);
	}
	for (uint32_t i = 0; i < program.address_count; i++) {
		printf("%s%4lu  %04lX  %5ld  %s\n", (i == 0) ? "MADRS\n" : "", (unsigned long)i,
			(unsigned long)program.addresses[i].value, (long)program.addresses[i].value, program.addresses[i].name);
	}
	printf("steps %lu of %d, coefficients %lu of %d, addresses %lu of %d, ring %lu words (RBL %lu, %lu bytes)\n",
		(unsigned long)program.step_count, SCSP_DSP_ISA_STEPS, (unsigned long)program.coef_count,
		SCSP_DSP_ISA_COEFS, (unsigned long)program.address_count, SCSP_DSP_ISA_ADDRESSES,
		(unsigned long)program.ring_words, (unsigned long)program.rbl, (unsigned long)(program.ring_words * 2));
	printf("sound RAM: %s\n", program.writes_memory ? "written" : "not written");
	if (program.ring_float) {
		printf("the ring is read as floats: clear it with %04XH\n", SCSP_DSP_ISA_SILENCE_FLOAT);
	}
	if (program.table_words != 0) {
		printf("table accesses: %lu words from the ring's start\n", (unsigned long)program.table_words);
	}
	if (program.adrs_used) {
		printf("an address takes ADRS_REG, known only as it runs: .ring says how long the ring is\n");
	}
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc < 2) {
		die_usage();
	}
	if ((strcmp(argv[1], "asm") == 0) && (argc == 6)) {
		return command_asm(argv[2], argv[3], argv[4], argv[5]);
	}
	if ((strcmp(argv[1], "list") == 0) && (argc == 3)) {
		return command_list(argv[2]);
	}
	die_usage();
}
