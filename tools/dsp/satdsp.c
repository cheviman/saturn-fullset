/**
 *    Name:         satdsp.c
 *    Description:  The SCU DSP's tools (#49): assembles a DSP program into the C the Saturn program compiles in,
 *                  into the words alone, or into a listing, and disassembles a program's words. The assembler is
 *                  dsp_asm.c, whose header has the language; the disassembler dsp_dis.c, which the emulator
 *                  compiles too.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satdsp asm <input.dsp> <output.c> <output.h> <symbol>
 *               const uint32_t <symbol>[<SYMBOL>_WORDS], the program as scu_dsp_program_load takes it, and in the
 *               header <SYMBOL>_WORDS and each label's address as <SYMBOL>_<LABEL>; saturn_add_dsp_program runs it.
 *               Labels that would give the same macro, or one of the header's own, are refused (#370).
 *           satdsp bin <input.dsp> <output.bin>      the words alone, big endian, as the SH-2 holds them
 *           satdsp list <input.dsp>                  each command's address, word and source line, on stdout
 *           satdsp dis <input.bin>                   each word's address, word and command, on stdout
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "dsp_asm.h"
#include "dsp_dis.h"

// The most a source or a binary may be, this tool's bound: a program is 256 commands, so its text is a few
// kilobytes and its words 1,024 bytes.
#define SOURCE_BYTES_MAX		(1024 * 1024)
#define MESSAGE_MAX			512
// Words on each line of the generated array.
#define VALUES_PER_LINE			4
// A word is 4 bytes, the first the highest: the SH-2's order.
#define WORD_BYTES			4
#define BYTE_BITS			8
#define BYTE_MASK			0xFF
// The longest symbol_upper this tool accepts, as satasset's.
#define SYMBOL_MAX			256
// What the header's own macros have after <SYMBOL>_, where a label has its name: the program's size and the guard.
#define SUFFIX_WORDS			"WORDS"
#define SUFFIX_GUARD			"DSP_H"

static _Noreturn void
die_usage(void)
{
	fprintf(stderr,
		"usage: satdsp asm <input.dsp> <output.c> <output.h> <symbol>\n"
		"       satdsp bin <input.dsp> <output.bin>\n"
		"       satdsp list <input.dsp>\n"
		"       satdsp dis <input.bin>\n");
	exit(2);
}

// The whole file, with a 0 after its last byte; NULL, with the reason on stderr, when it can't be read.
static char *
file_read(const char *path, size_t *size_out)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "satdsp: %s: cannot read\n", path);
		return NULL;
	}
	char *data = malloc(SOURCE_BYTES_MAX + 1);
	if (!data) {
		fprintf(stderr, "satdsp: out of memory\n");
		fclose(f);
		return NULL;
	}
	const size_t size = fread(data, 1, SOURCE_BYTES_MAX + 1, f);
	fclose(f);
	if (size > SOURCE_BYTES_MAX) {
		fprintf(stderr, "satdsp: %s: larger than %d bytes\n", path, SOURCE_BYTES_MAX);
		free(data);
		return NULL;
	}
	data[size] = '\0';
	*size_out = size;
	return data;
}

// A path's last part: what the generated files and the messages name.
static const char *
base_name(const char *path)
{
	const char *base = path;

	for (const char *p = path; *p; p++) {
		if (*p == '/' || *p == '\\') {
			base = p + 1;
		}
	}
	return base;
}

// Reads and assembles a source. Returns 0, or 1 with the error on stderr. The warnings go to stderr too.
static int
source_assemble(const char *path, DspProgram *program, char **source_out)
{
	char message[MESSAGE_MAX];
	size_t size;
	char *source = file_read(path, &size);

	if (!source) {
		return 1;
	}
	// A 0 inside the text would end the assembly early without a word.
	if (strlen(source) != size) {
		fprintf(stderr, "satdsp: %s: not a text file\n", path);
		free(source);
		return 1;
	}
	if (dsp_assemble(source, base_name(path), program, message, sizeof(message)) != 0) {
		fprintf(stderr, "satdsp: %s\n", message);
		free(source);
		return 1;
	}
	fputs(program->warnings, stderr);
	if (program->count == 0) {
		fprintf(stderr, "satdsp: %s: no command\n", path);
		free(source);
		return 1;
	}
	if (source_out) {
		*source_out = source;
	} else {
		free(source);
	}
	return 0;
}

// name as a C macro's: upper case, and whatever is not a letter or a digit an underscore.
static void
macro_name(const char *name, char *out, size_t size)
{
	size_t n = 0;

	for (; *name && n + 1 < size; name++) {
		const unsigned char c = (unsigned char)*name;
		out[n++] = isalnum(c) ? (char)toupper(c) : '_';
	}
	out[n] = '\0';
}

// Whether a label's macro is another's or one of the header's own: 0, or 1 with the first on stderr, named with its
// line. The assembler takes names as written (dsp_asm.h), but a macro has none of their case and the same underscore
// for a '.' and a '_', so two labels it tells apart can share one, and C would take only the last one's address
// (#370). A label named words would change the array's size, and C then drops the words past it with a warning. A name
// starts with a letter, '_' or '.', so <SYMBOL>_<LABEL> is always a C identifier. Only asm writes macros: the other
// commands take these programs.
static int
macros_clash(const char *input, const DspProgram *program, const char *upper)
{
	char macros[2][DSP_NAME_MAX + 1];

	for (uint32_t i = 0; i < program->label_count; i++) {
		const DspLabel *label = &program->labels[i];
		const char *own = NULL;

		macro_name(label->name, macros[0], sizeof(macros[0]));
		if (strcmp(macros[0], SUFFIX_WORDS) == 0) {
			own = "the program's size";
		} else if (strcmp(macros[0], SUFFIX_GUARD) == 0) {
			own = "the header's include guard";
		}
		if (own) {
			fprintf(stderr, "satdsp: %s:%d: the label '%s' gives the C macro %s_%s, as %s\n", base_name(input),
				label->line, label->name, upper, macros[0], own);
			return 1;
		}
		for (uint32_t k = 0; k < i; k++) {
			const DspLabel *first = &program->labels[k];

			macro_name(first->name, macros[1], sizeof(macros[1]));
			if (strcmp(macros[0], macros[1]) == 0) {
				fprintf(stderr, "satdsp: %s:%d: the label '%s' gives the C macro %s_%s, as the label '%s', line %d\n",
					base_name(input), label->line, label->name, upper, macros[0], first->name, first->line);
				return 1;
			}
		}
	}
	return 0;
}

static int
is_c_identifier(const char *name)
{
	if (!(isalpha((unsigned char)name[0]) || name[0] == '_')) {
		return 0;
	}
	for (const char *p = name; *p; p++) {
		if (!(isalnum((unsigned char)*p) || *p == '_')) {
			return 0;
		}
	}
	return strlen(name) <= SYMBOL_MAX;
}

static int
command_asm(const char *input, const char *output_c, const char *output_h, const char *symbol)
{
	static DspProgram program;
	char upper[SYMBOL_MAX + 1];

	if (!is_c_identifier(symbol)) {
		fprintf(stderr, "satdsp: '%s' is not a C identifier\n", symbol);
		return 2;
	}
	if (source_assemble(input, &program, NULL) != 0) {
		return 1;
	}
	macro_name(symbol, upper, sizeof(upper));
	if (macros_clash(input, &program, upper)) {
		return 1;
	}

	// Binary mode, so the files are the same bytes on every platform.
	FILE *fh = fopen(output_h, "wb");
	if (!fh) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output_h);
		return 1;
	}
	fprintf(fh, "/* Generated by satdsp from %s: the build writes it again, do not edit. */\n", base_name(input));
	fprintf(fh, "#ifndef %s_" SUFFIX_GUARD "\n#define %s_" SUFFIX_GUARD "\n\n#include <stdint.h>\n\n", upper, upper);
	fprintf(fh, "/* The program's commands, from address 0. */\n");
	fprintf(fh, "#define %s_" SUFFIX_WORDS " %lu\n", upper, (unsigned long)program.count);
	if (program.label_count != 0) {
		fprintf(fh, "\n/* Each label's address: what the DSP's program counter is set to. */\n");
	}
	for (uint32_t i = 0; i < program.label_count; i++) {
		char label[DSP_NAME_MAX + 1];
		macro_name(program.labels[i].name, label, sizeof(label));
		fprintf(fh, "#define %s_%s %lu\n", upper, label, (unsigned long)program.labels[i].address);
	}
	fprintf(fh, "\nextern const uint32_t %s[%s_" SUFFIX_WORDS "];\n\n#endif\n", symbol, upper);
	if (fclose(fh) != 0) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output_h);
		return 1;
	}

	FILE *fc = fopen(output_c, "wb");
	if (!fc) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output_c);
		return 1;
	}
	fprintf(fc, "/* Generated by satdsp from %s: the build writes it again, do not edit. */\n", base_name(input));
	fprintf(fc, "#include \"%s\"\n\nconst uint32_t %s[%s_" SUFFIX_WORDS "] = {\n", base_name(output_h), symbol, upper);
	for (uint32_t i = 0; i < program.count; i++) {
		const int first = (i % VALUES_PER_LINE == 0);
		const int last = (i % VALUES_PER_LINE == VALUES_PER_LINE - 1 || i + 1 == program.count);
		fprintf(fc, "%s0x%08lX%s%s", first ? "\t" : " ", (unsigned long)program.words[i],
			(i + 1 == program.count) ? "" : ",", last ? "\n" : "");
	}
	fprintf(fc, "};\n");
	if (fclose(fc) != 0) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output_c);
		return 1;
	}
	return 0;
}

static int
command_bin(const char *input, const char *output)
{
	static DspProgram program;

	if (source_assemble(input, &program, NULL) != 0) {
		return 1;
	}
	FILE *f = fopen(output, "wb");
	if (!f) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output);
		return 1;
	}
	for (uint32_t i = 0; i < program.count; i++) {
		for (int b = WORD_BYTES - 1; b >= 0; b--) {
			fputc((int)((program.words[i] >> (b * BYTE_BITS)) & BYTE_MASK), f);
		}
	}
	if (fclose(f) != 0) {
		fprintf(stderr, "satdsp: %s: cannot write\n", output);
		return 1;
	}
	return 0;
}

// The listing: each command's address and word beside its source line; a gap an ORG left as the END it holds.
static int
command_list(const char *input)
{
	static DspProgram program;
	char *source;

	if (source_assemble(input, &program, &source) != 0) {
		return 1;
	}
	// The address each source line's command is at, by walking the lines as the assembler numbered them.
	const char *line = source;
	int number = 0;
	uint32_t address = 0;
	while (*line != '\0') {
		const char *end = line;
		while (*end != '\0' && *end != '\n') {
			end++;
		}
		int length = (int)(end - line);
		if (length > 0 && line[length - 1] == '\r') {
			length--;
		}
		number++;
		while (address < program.count && program.lines[address] == 0) {
			printf("%02lX  %08lX  ; (ORG's gap)\n", (unsigned long)address, (unsigned long)program.words[address]);
			address++;
		}
		if (address < program.count && program.lines[address] == number) {
			printf("%02lX  %08lX  %.*s\n", (unsigned long)address, (unsigned long)program.words[address], length, line);
			address++;
		} else {
			printf("              %.*s\n", length, line);
		}
		line = (*end == '\n') ? end + 1 : end;
	}
	free(source);
	return 0;
}

static int
command_dis(const char *input)
{
	size_t size;
	char *data = file_read(input, &size);
	char text[DSP_DISASSEMBLY_MAX];

	if (!data) {
		return 1;
	}
	if (size == 0 || size % WORD_BYTES != 0 || size > DSP_PROGRAM_WORDS * WORD_BYTES) {
		fprintf(stderr, "satdsp: %s: %lu bytes is not 1 to %d words of %d bytes\n", input, (unsigned long)size,
			DSP_PROGRAM_WORDS, WORD_BYTES);
		free(data);
		return 1;
	}
	for (size_t i = 0; i < size / WORD_BYTES; i++) {
		uint32_t word = 0;
		for (int b = 0; b < WORD_BYTES; b++) {
			word = (word << BYTE_BITS) | (uint8_t)data[i * WORD_BYTES + (size_t)b];
		}
		printf("%02lX  %08lX  %s\n", (unsigned long)i, (unsigned long)word, dsp_disassemble(word, text, sizeof(text)));
	}
	free(data);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc < 2) {
		die_usage();
	}
	if (strcmp(argv[1], "asm") == 0 && argc == 6) {
		return command_asm(argv[2], argv[3], argv[4], argv[5]);
	}
	if (strcmp(argv[1], "bin") == 0 && argc == 4) {
		return command_bin(argv[2], argv[3]);
	}
	if (strcmp(argv[1], "list") == 0 && argc == 3) {
		return command_list(argv[2]);
	}
	if (strcmp(argv[1], "dis") == 0 && argc == 3) {
		return command_dis(argv[2]);
	}
	die_usage();
}
