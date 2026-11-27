/**
 *    Name:         po.c
 *    Description:  satasset's strings format (#38): a game's strings, one gettext PO file per language (each
 *                  msgid the string's name, its msgstr the text), into one table of UTF-8 strings, refused
 *                  when a string has a character the font's characters file lacks.
 *    Version:      0.1.1
 *    Created:      25-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written from the PO format as GNU gettext's manual gives it ("The Format of PO Files"), the subset
 *    translators' tools (Poedit, Weblate) write, with no third party's code (docs/decisions.md).
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chars.h"
#include "po.h"

// The byte order mark a file may start with (U+FEFF in UTF-8).
#define BOM_BYTE_0 0xEF
#define BOM_BYTE_1 0xBB
#define BOM_BYTE_2 0xBF
#define BOM_LENGTH 3
// The arguments before the PO files: satasset strings <chars.txt> <output.c> <output.h> <symbol>.
#define ARG_CHARS 2
#define ARG_OUT_C 3
#define ARG_OUT_H 4
#define ARG_SYMBOL 5
#define ARG_FIRST_PO 6
#define PO_EXTENSION ".po"
// The header's line that names the charset, and the one this reader takes.
#define CONTENT_TYPE "Content-Type:"
#define CHARSET "charset="
#define CHARSET_UTF8 "UTF-8"
// The flag that marks a translation not finished (gettext's "#, fuzzy").
#define FLAG_FUZZY "fuzzy"
// A buffer's first size; it doubles from there.
#define BUF_FIRST 64
// The console's languages in the order the BIOS numbers them in SMEM4's low nibble (Janus's smpc/smem.h, measured
// on the native emulator running the BIOS, docs/decisions.md), each by the ISO 639-1 code a language's file is
// named with, and its name for the generated file's comments.
#define CONSOLE_LANGUAGES 6
static const char *const CONSOLE_CODES[CONSOLE_LANGUAGES] = { "en", "de", "fr", "es", "it", "ja" };
static const char *const CONSOLE_NAMES[CONSOLE_LANGUAGES] = { "English", "German", "French", "Spanish", "Italian",
	"Japanese" };
// A file's name may say its region after the code: es_AR.po is Spanish.
#define REGION_SEPARATOR '_'

// A growing byte string, always NUL-terminated.
typedef struct {
	char *data;
	size_t len;
	size_t cap;
} Buf;

// An entry: msgid and msgstr with their escapes resolved, the lines they start on, and whether "#, fuzzy" came
// before it.
typedef struct {
	char *key;
	char *text;
	int key_line;
	int text_line;
	int fuzzy;
} PoEntry;

// A file's entries in its order, the header (msgid "") among them.
typedef struct {
	PoEntry *entries;
	int count;
} PoFile;

static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

static void *
xrealloc(void *p, size_t size)
{
	p = realloc(p, size ? size : 1);
	if (!p) {
		die_memory();
	}
	return p;
}

static void
buf_add(Buf *b, char c)
{
	if (b->len + 2 > b->cap) {
		b->cap = b->cap ? b->cap * 2 : BUF_FIRST;
		b->data = (char *)xrealloc(b->data, b->cap);
	}
	b->data[b->len++] = c;
	b->data[b->len] = '\0';
}

// buf's text, "" when nothing was added; the Buf is empty after.
static char *
buf_take(Buf *b)
{
	if (!b->data) {
		buf_add(b, '\0');
		b->len = 0;
	}
	char *s = b->data;
	memset(b, 0, sizeof(*b));
	return s;
}

static void
error_at(const char *path, int line, const char *fmt, ...)
{
	va_list args;
	if (line > 0) {
		fprintf(stderr, "satasset: %s:%d: ", path, line);
	} else {
		fprintf(stderr, "satasset: %s: ", path);
	}
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fprintf(stderr, "\n");
}

static int
is_c_ident(const char *s)
{
	if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || *s == '_')) {
		return 0;
	}
	for (s++; *s; s++) {
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_')) {
			return 0;
		}
	}
	return 1;
}

static void
upper_into(char *dst, const char *src)
{
	for (; *src; src++, dst++) {
		*dst = (*src >= 'a' && *src <= 'z') ? (char)(*src - 'a' + 'A') : *src;
	}
	*dst = '\0';
}

static const char *
basename_of(const char *path)
{
	const char *last = path;
	for (const char *p = path; *p; p++) {
		if (*p == '/' || *p == '\\') {
			last = p + 1;
		}
	}
	return last;
}

static void
po_free(PoFile *po)
{
	for (int i = 0; i < po->count; i++) {
		free(po->entries[i].key);
		free(po->entries[i].text);
	}
	free(po->entries);
	memset(po, 0, sizeof(*po));
}

// s points at the '"' that opens a PO string on line `line` of path. Appends the string's bytes, escapes
// resolved, to out. After the closing '"' only spaces and tabs may follow to the line's end (s is the rest of
// the line, NUL-terminated, the LF and a CR before it already cut). Returns 0, or prints the error (error_at)
// and returns 1.
static int po_string(const char *path, int line, const char *s, Buf *out);

// Reads path whole and fills po (memset to 0 first, so nothing is freed that wasn't allocated here); returns 0,
// or prints the error and returns 1 with po freed.
static int po_read(const char *path, PoFile *po);

// The header's text (its msgstr): returns 1 when no line starts with CONTENT_TYPE, or when that line's
// CHARSET value (up to ';', a space or the line's end) is CHARSET_UTF8 ignoring case; else prints
// "charset <value>: only UTF-8 is read" at path:line and returns 0.
static int header_charset_ok(const char *path, int line, const char *header);

// An entry's text: well-formed UTF-8 (utf8_decode on every sequence), and every character but LF in chars.
// Returns 1, or prints the error at path:e->text_line and returns 0.
static int text_ok(const char *path, const PoEntry *e, const Chars *chars, const char *chars_path);

// Writes text as the body of a C string literal (no quotes): '"' -> \", '\\' -> \\, LF -> \n, a '?' right
// after a '?' -> \? (so no trigraph can form), every other byte as it is.
static void write_c_string(FILE *f, const char *text);

// The entry of po named key, or NULL; the header (key "") is never a string.
static const PoEntry *
entry_find(const PoFile *po, const char *key)
{
	for (int i = 0; i < po->count; i++) {
		if (strcmp(po->entries[i].key, key) == 0) {
			return &po->entries[i];
		}
	}
	return NULL;
}

// A language's name: the file's base name without PO_EXTENSION, in name (size bytes); 0 when the file
// doesn't end in it or the name upper-cased isn't letters, digits and '_'.
static int
language_name(const char *path, char *name, size_t size)
{
	const char *base = basename_of(path);
	size_t len = strlen(base);
	size_t ext = strlen(PO_EXTENSION);
	if (len <= ext || strcmp(base + len - ext, PO_EXTENSION) != 0 || len - ext >= size) {
		return 0;
	}
	memcpy(name, base, len - ext);
	name[len - ext] = '\0';
	for (const char *p = name; *p; p++) {
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) {
			return 0;
		}
	}
	return 1;
}

// The game's language for the console's language c: the first file named by its code (any case, a region after a
// '_' allowed), else the first file, the base language.
static int
console_language(char *const *names, int languages, int c)
{
	size_t n = strlen(CONSOLE_CODES[c]);
	for (int l = 0; l < languages; l++) {
		int same = 1;
		for (size_t k = 0; k < n && same; k++) {
			char a = names[l][k];
			same = a != '\0' && ((a >= 'A' && a <= 'Z') ? (char)(a - 'A' + 'a') : a) == CONSOLE_CODES[c][k];
		}
		if (same && (names[l][n] == '\0' || names[l][n] == REGION_SEPARATOR)) {
			return l;
		}
	}
	return 0;
}

// One file's own rules: the header's charset, then every string's name, uniqueness, fuzzy flag, text and
// characters. Returns 0 or 1 (refused, the reason printed).
static int
file_check(const char *path, const PoFile *po, const Chars *chars, const char *chars_path)
{
	for (int i = 0; i < po->count; i++) {
		const PoEntry *e = &po->entries[i];
		if (e->key[0] == '\0') {
			if (!header_charset_ok(path, e->text_line, e->text)) {
				return 1;
			}
			continue;
		}
		if (!is_c_ident(e->key)) {
			error_at(path, e->key_line, "msgid \"%s\" is not a C identifier (a string's name)", e->key);
			return 1;
		}
		for (int j = 0; j < i; j++) {
			if (strcmp(po->entries[j].key, e->key) == 0) {
				error_at(path, e->key_line, "%s is already at line %d", e->key, po->entries[j].key_line);
				return 1;
			}
		}
		if (e->fuzzy) {
			error_at(path, e->key_line, "%s is marked fuzzy (not translated yet)", e->key);
			return 1;
		}
		if (e->text[0] == '\0') {
			error_at(path, e->text_line, "%s has no text (its msgstr is empty)", e->key);
			return 1;
		}
		if (!text_ok(path, e, chars, chars_path)) {
			return 1;
		}
	}
	return 0;
}

int
po_main(int argc, char **argv)
{
	if (argc <= ARG_FIRST_PO || !is_c_ident(argv[ARG_SYMBOL])) {
		fprintf(stderr, "usage: satasset %s <chars.txt> <output.c> <output.h> <symbol> <language.po>...\n", PO_FORMAT);
		return 2;
	}
	for (int i = ARG_CHARS; i < argc; i++) {
		if (strncmp(argv[i], "--", 2) == 0) {
			fprintf(stderr, "satasset: '%s' is not an option of %s\n", argv[i], PO_FORMAT);
			return 2;
		}
	}
	const char *chars_path = argv[ARG_CHARS];
	const char *symbol = argv[ARG_SYMBOL];
	int languages = argc - ARG_FIRST_PO;
	size_t name_size = strlen(symbol) + 1;
	for (int i = ARG_FIRST_PO; i < argc; i++) {
		size_t n = strlen(argv[i]) + 1;
		name_size = n > name_size ? n : name_size;
	}

	Chars chars;
	if (chars_read(chars_path, &chars)) {
		return 1;
	}
	PoFile *files = (PoFile *)xrealloc(NULL, sizeof(PoFile) * (size_t)languages);
	char **names = (char **)xrealloc(NULL, sizeof(char *) * (size_t)languages);
	memset(files, 0, sizeof(PoFile) * (size_t)languages);
	memset(names, 0, sizeof(char *) * (size_t)languages);
	char *upper = (char *)xrealloc(NULL, name_size);
	char *other = (char *)xrealloc(NULL, name_size);
	int failed = 1;
	const PoFile *first = &files[0];
	const char *first_path = argv[ARG_FIRST_PO];

	for (int l = 0; l < languages; l++) {
		const char *path = argv[ARG_FIRST_PO + l];
		names[l] = (char *)xrealloc(NULL, name_size);
		if (!language_name(path, names[l], name_size)) {
			error_at(path, 0, "a language's file is <name>%s, the name letters, digits and '_'", PO_EXTENSION);
			goto done;
		}
		upper_into(upper, names[l]);
		for (int k = 0; k < l; k++) {
			upper_into(other, names[k]);
			if (strcmp(upper, other) == 0) {
				error_at(path, 0, "language %s is already %s", names[l], argv[ARG_FIRST_PO + k]);
				goto done;
			}
		}
		if (po_read(path, &files[l]) || file_check(path, &files[l], &chars, chars_path)) {
			goto done;
		}
	}

	// The names are upper-cased too (their macros, and the check below), so the buffers take the longest of the
	// first file's names as well as the paths and the symbol: a name longer than every argument wrote past them
	// (#199). Only the first file's names are upper-cased; the others are compared to them as they are.
	for (int i = 0; i < first->count; i++) {
		size_t n = strlen(first->entries[i].key) + 1;
		name_size = n > name_size ? n : name_size;
	}
	upper = (char *)xrealloc(upper, name_size);
	other = (char *)xrealloc(other, name_size);

	// The strings are the first file's, in its order; two names one once upper-cased would be one macro.
	for (int i = 0; i < first->count; i++) {
		const PoEntry *e = &first->entries[i];
		upper_into(upper, e->key);
		for (int j = 0; j < i && e->key[0]; j++) {
			upper_into(other, first->entries[j].key);
			if (first->entries[j].key[0] && strcmp(upper, other) == 0) {
				error_at(first_path, e->key_line, "%s and %s are one name in capitals", first->entries[j].key, e->key);
				goto done;
			}
		}
	}
	// Every other file has the same names.
	for (int l = 1; l < languages; l++) {
		const char *path = argv[ARG_FIRST_PO + l];
		for (int i = 0; i < first->count; i++) {
			const PoEntry *e = &first->entries[i];
			if (e->key[0] && !entry_find(&files[l], e->key)) {
				error_at(path, 0, "%s is missing (%s:%d has it)", e->key, first_path, e->key_line);
				goto done;
			}
		}
		for (int i = 0; i < files[l].count; i++) {
			const PoEntry *e = &files[l].entries[i];
			if (e->key[0] && !entry_find(first, e->key)) {
				error_at(path, e->key_line, "%s is not in %s", e->key, first_path);
				goto done;
			}
		}
	}

	int strings = 0;
	for (int i = 0; i < first->count; i++) {
		strings += first->entries[i].key[0] != '\0';
	}
	char *sym_upper = (char *)xrealloc(NULL, strlen(symbol) + 1);
	upper_into(sym_upper, symbol);

	FILE *fh = fopen(argv[ARG_OUT_H], "wb");
	FILE *fc = fopen(argv[ARG_OUT_C], "wb");
	if (!fh || !fc) {
		fprintf(stderr, "satasset: %s: cannot write\n", !fh ? argv[ARG_OUT_H] : argv[ARG_OUT_C]);
		if (fh) {
			fclose(fh);
		}
		if (fc) {
			fclose(fc);
		}
		free(sym_upper);
		goto done;
	}
	// The generated files' first line names every source: the characters file, then the PO files.
	for (int k = 0; k < 2; k++) {
		FILE *f = k ? fc : fh;
		fprintf(f, "/* Generated by satasset from %s", basename_of(chars_path));
		for (int l = 0; l < languages; l++) {
			fprintf(f, ", %s", basename_of(argv[ARG_FIRST_PO + l]));
		}
		fprintf(f, " (%s): the build writes it again, do not edit. */\n", PO_FORMAT);
	}
	fprintf(fh, "#ifndef SATASSET_%s_H\n#define SATASSET_%s_H\n\n#include <stdint.h>\n\n", sym_upper, sym_upper);
	fprintf(fh, "#define %s_LANGUAGES %d\n#define %s_STRINGS %d\n#define %s_CONSOLE_LANGUAGES %d\n\n", sym_upper,
		languages, sym_upper, strings, sym_upper, CONSOLE_LANGUAGES);
	for (int l = 0; l < languages; l++) {
		upper_into(upper, names[l]);
		fprintf(fh, "#define %s_LANG_%s %d\n", sym_upper, upper, l);
	}
	fprintf(fh, "\n");
	for (int i = 0, s = 0; i < first->count; i++) {
		if (first->entries[i].key[0]) {
			upper_into(upper, first->entries[i].key);
			fprintf(fh, "#define %s_STR_%s %d\n", sym_upper, upper, s++);
		}
	}
	fprintf(fh, "\nextern const char *const %s[%s_LANGUAGES][%s_STRINGS];\n", symbol, sym_upper, sym_upper);
	fprintf(fh, "extern const uint8_t %s_console[%s_CONSOLE_LANGUAGES];\n\n#endif\n", symbol, sym_upper);

	fprintf(fc, "#include \"%s\"\n\nconst char *const %s[%s_LANGUAGES][%s_STRINGS] = {\n", basename_of(argv[ARG_OUT_H]),
		symbol, sym_upper, sym_upper);
	for (int l = 0; l < languages; l++) {
		fprintf(fc, "\t/* %s */\n\t{\n", names[l]);
		for (int i = 0; i < first->count; i++) {
			if (first->entries[i].key[0]) {
				fprintf(fc, "\t\t\"");
				write_c_string(fc, entry_find(&files[l], first->entries[i].key)->text);
				fprintf(fc, "\",\n");
			}
		}
		fprintf(fc, "\t},\n");
	}
	fprintf(fc, "};\n");
	// The game's language for each of the console's (smpc_smem_language_get), by the files' names.
	fprintf(fc, "\nconst uint8_t %s_console[%s_CONSOLE_LANGUAGES] = {\n", symbol, sym_upper);
	for (int c = 0; c < CONSOLE_LANGUAGES; c++) {
		upper_into(upper, names[console_language(names, languages, c)]);
		fprintf(fc, "\t%s_LANG_%s, /* %s */\n", sym_upper, upper, CONSOLE_NAMES[c]);
	}
	fprintf(fc, "};\n");
	free(sym_upper);
	failed = (fclose(fh) != 0) | (fclose(fc) != 0);
	if (failed) {
		fprintf(stderr, "satasset: cannot write the outputs\n");
	}

done:
	for (int l = 0; l < languages; l++) {
		po_free(&files[l]);
		free(names[l]);
	}
	free(files);
	free(names);
	free(upper);
	free(other);
	chars_free(&chars);
	return failed;
}

// A line's ends and the blanks around a PO line's words and strings.
#define LF '\n'
#define CR '\r'
#define SPACE ' '
#define TAB '\t'
#define QUOTE '"'
#define BACKSLASH '\\'
// The escapes a PO string takes (gettext writes these four), and what each stands for.
#define ESC_LF 'n'
#define ESC_TAB 't'
// A line's keywords and comments (the gettext manual, "The Format of PO Files").
#define KEY_MSGID "msgid"
#define KEY_MSGSTR "msgstr"
#define KEY_MSGCTXT "msgctxt"
#define KEY_MSGID_PLURAL "msgid_plural"
#define KEY_MSGSTR_INDEX "msgstr["
#define COMMENT '#'
#define COMMENT_OBSOLETE "#~"
#define COMMENT_FLAGS "#,"
#define FLAG_SEPARATOR ','
// The question mark a trigraph starts with: two in a row in a C string would start one.
#define QUESTION '?'
// Where the charset's value ends in a Content-Type line.
#define CHARSET_END ';'
// An entry list's first size; it doubles from there.
#define ENTRIES_FIRST 16

static int
is_blank(char c)
{
	return c == SPACE || c == TAB;
}

// s starts with word and a blank after it.
static int
starts_word(const char *s, const char *word)
{
	size_t n = strlen(word);
	return strncmp(s, word, n) == 0 && is_blank(s[n]);
}

// The flags after "#,": whether one of them, blanks trimmed, is FLAG_FUZZY.
static int
flags_fuzzy(const char *s)
{
	while (*s) {
		while (is_blank(*s)) {
			s++;
		}
		const char *start = s;
		while (*s && *s != FLAG_SEPARATOR) {
			s++;
		}
		const char *end = s;
		while (end > start && is_blank(end[-1])) {
			end--;
		}
		if ((size_t)(end - start) == strlen(FLAG_FUZZY) && strncmp(start, FLAG_FUZZY, strlen(FLAG_FUZZY)) == 0) {
			return 1;
		}
		if (*s) {
			s++;
		}
	}
	return 0;
}

static int
po_string(const char *path, int line, const char *s, Buf *out)
{
	for (s++; *s && *s != QUOTE; s++) {
		if (*s != BACKSLASH) {
			buf_add(out, *s);
			continue;
		}
		s++;
		switch (*s) {
		case ESC_LF:
			buf_add(out, LF);
			break;
		case ESC_TAB:
			buf_add(out, TAB);
			break;
		case QUOTE:
		case BACKSLASH:
			buf_add(out, *s);
			break;
		case '\0':
			error_at(path, line, "a string not closed on its line");
			return 1;
		default:
			error_at(path, line, "escape \\%c is not taken", *s);
			return 1;
		}
	}
	if (*s != QUOTE) {
		error_at(path, line, "a string not closed on its line");
		return 1;
	}
	for (s++; is_blank(*s); s++) {
	}
	if (*s) {
		error_at(path, line, "text after a string");
		return 1;
	}
	return 0;
}

// The entry po_read is filling: a new one at the end of po.
static PoEntry *
entry_add(PoFile *po, int *cap, int line, int fuzzy)
{
	if (po->count == *cap) {
		*cap = *cap ? *cap * 2 : ENTRIES_FIRST;
		po->entries = (PoEntry *)xrealloc(po->entries, sizeof(PoEntry) * (size_t)*cap);
	}
	PoEntry *e = &po->entries[po->count++];
	memset(e, 0, sizeof(*e));
	e->key_line = line;
	e->fuzzy = fuzzy;
	return e;
}

static int
po_read(const char *path, PoFile *po)
{
	memset(po, 0, sizeof(*po));
	FILE *f = fopen(path, "rb");
	if (!f) {
		error_at(path, 0, "cannot read");
		return 1;
	}
	Buf file = { NULL, 0, 0 };
	int c;
	while ((c = fgetc(f)) != EOF) {
		buf_add(&file, (char)c);
	}
	int read_failed = ferror(f);
	fclose(f);
	char *data = buf_take(&file);
	if (read_failed) {
		free(data);
		error_at(path, 0, "cannot read");
		return 1;
	}

	char *p = data;
	if ((unsigned char)p[0] == BOM_BYTE_0 && (unsigned char)p[1] == BOM_BYTE_1 && (unsigned char)p[2] == BOM_BYTE_2) {
		p += BOM_LENGTH;
	}
	int cap = 0;
	int fuzzy = 0;
	// What a string alone continues: the last entry's msgid (KEY), its msgstr (TEXT), or nothing yet.
	enum { NONE, KEY, TEXT } last = NONE;
	Buf key = { NULL, 0, 0 };
	Buf text = { NULL, 0, 0 };
	PoEntry *e = NULL;
	int failed = 0;
	for (int line = 1; *p && !failed; line++) {
		char *end = strchr(p, LF);
		char *next = end ? end + 1 : p + strlen(p);
		if (end) {
			*end = '\0';
			if (end > p && end[-1] == CR) {
				end[-1] = '\0';
			}
		}
		char *s = p;
		p = next;
		while (is_blank(*s)) {
			s++;
		}
		if (*s == '\0' || strncmp(s, COMMENT_OBSOLETE, strlen(COMMENT_OBSOLETE)) == 0) {
			continue;
		}
		if (strncmp(s, COMMENT_FLAGS, strlen(COMMENT_FLAGS)) == 0) {
			fuzzy = flags_fuzzy(s + strlen(COMMENT_FLAGS));
			continue;
		}
		if (*s == COMMENT) {
			continue;
		}
		if (strncmp(s, KEY_MSGCTXT, strlen(KEY_MSGCTXT)) == 0) {
			error_at(path, line, "msgctxt is not taken: a string's msgid is its name");
			failed = 1;
		} else if (strncmp(s, KEY_MSGID_PLURAL, strlen(KEY_MSGID_PLURAL)) == 0 ||
		    strncmp(s, KEY_MSGSTR_INDEX, strlen(KEY_MSGSTR_INDEX)) == 0) {
			error_at(path, line, "plural forms are not taken");
			failed = 1;
		} else if (starts_word(s, KEY_MSGID)) {
			if (e && !e->text) {
				error_at(path, e->key_line, "msgid \"%s\" has no msgstr", e->key);
				failed = 1;
				break;
			}
			e = entry_add(po, &cap, line, fuzzy);
			fuzzy = 0;
			last = KEY;
			for (s += strlen(KEY_MSGID); is_blank(*s); s++) {
			}
			failed = (*s != QUOTE) ? (error_at(path, line, "not a PO line"), 1) : po_string(path, line, s, &key);
			e->key = buf_take(&key);
		} else if (starts_word(s, KEY_MSGSTR)) {
			if (!e || e->text) {
				error_at(path, line, "msgstr with no msgid");
				failed = 1;
				break;
			}
			e->text_line = line;
			last = TEXT;
			for (s += strlen(KEY_MSGSTR); is_blank(*s); s++) {
			}
			failed = (*s != QUOTE) ? (error_at(path, line, "not a PO line"), 1) : po_string(path, line, s, &text);
			e->text = buf_take(&text);
		} else if (*s == QUOTE) {
			if (last == NONE) {
				error_at(path, line, "a string with no msgid or msgstr before it");
				failed = 1;
				break;
			}
			// A continuation: the string so far, then this line's.
			char **into = (last == KEY) ? &e->key : &e->text;
			for (const char *q = *into; *q; q++) {
				buf_add(last == KEY ? &key : &text, *q);
			}
			failed = po_string(path, line, s, last == KEY ? &key : &text);
			free(*into);
			*into = buf_take(last == KEY ? &key : &text);
		} else {
			error_at(path, line, "not a PO line");
			failed = 1;
		}
	}
	if (!failed && e && !e->text) {
		error_at(path, e->key_line, "msgid \"%s\" has no msgstr", e->key);
		failed = 1;
	}
	free(key.data);
	free(text.data);
	free(data);
	if (failed) {
		// An entry cut short may have a msgid and no msgstr yet: po_free frees both, NULL among them.
		po_free(po);
		return 1;
	}
	return 0;
}

static int
header_charset_ok(const char *path, int line, const char *header)
{
	for (const char *p = header; *p; p = strchr(p, LF) ? strchr(p, LF) + 1 : p + strlen(p)) {
		if (strncmp(p, CONTENT_TYPE, strlen(CONTENT_TYPE)) != 0) {
			continue;
		}
		const char *end = strchr(p, LF) ? strchr(p, LF) : p + strlen(p);
		const char *v = strstr(p, CHARSET);
		if (!v || v >= end) {
			return 1;
		}
		v += strlen(CHARSET);
		const char *start = v;
		while (v < end && *v != CHARSET_END && !is_blank(*v)) {
			v++;
		}
		size_t len = (size_t)(v - start);
		int same = len == strlen(CHARSET_UTF8);
		for (size_t k = 0; same && k < len; k++) {
			char a = start[k];
			a = (a >= 'a' && a <= 'z') ? (char)(a - 'a' + 'A') : a;
			same = a == CHARSET_UTF8[k];
		}
		if (!same) {
			error_at(path, line, "charset %.*s: only UTF-8 is read", (int)len, start);
		}
		return same;
	}
	return 1;
}

static int
text_ok(const char *path, const PoEntry *e, const Chars *chars, const char *chars_path)
{
	const unsigned char *s = (const unsigned char *)e->text;
	size_t n = strlen(e->text);
	while (n) {
		uint32_t point;
		int len = utf8_decode(s, n, &point);
		if (len == 0) {
			error_at(path, e->text_line, "%s: its text is not UTF-8", e->key);
			return 0;
		}
		if (point != (uint32_t)LF) {
			int found = 0;
			for (int i = 0; i < chars->count; i++) {
				if (chars->points[i] == point) {
					found = 1;
					break;
				}
			}
			if (!found) {
				error_at(path, e->text_line, "%s: '%.*s' (U+%04X) is not in %s", e->key, len, (const char *)s,
				           (unsigned)point, chars_path);
				return 0;
			}
		}
		s += len;
		n -= (size_t)len;
	}
	return 1;
}

static void
write_c_string(FILE *f, const char *text)
{
	int prev_q = 0;
	for (const char *p = text; *p; p++) {
		char c = *p;
		if (c == QUOTE) {
			fputc(BACKSLASH, f);
			fputc(QUOTE, f);
			prev_q = 0;
		} else if (c == BACKSLASH) {
			fputc(BACKSLASH, f);
			fputc(BACKSLASH, f);
			prev_q = 0;
		} else if (c == LF) {
			fputc(BACKSLASH, f);
			fputc(ESC_LF, f);
			prev_q = 0;
		} else if (c == QUESTION && prev_q) {
			fputc(BACKSLASH, f);
			fputc(QUESTION, f);
			prev_q = 1;
		} else {
			fputc(c, f);
			prev_q = (c == QUESTION);
		}
	}
}
