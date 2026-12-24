/**
 *    Name:         project.c
 *    Description:  Which version of Janus a project is built with, and its move to another (#43). janus-version.txt, a
 *                  file of the project's own, names it; CMakeUserPresets.json, .vscode/settings.json and .mcp.json,
 *                  this computer's (git ignores them), have its folder. janus pin writes both; janus migrate also goes
 *                  through the project's sources for what changed between the two versions.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What changed is read from the package's own CHANGELOG.md: its "Changed" and "Removed" entries name every function,
 *    macro, type and field a program would no longer find (sdk/tests/api_changes.py fails on one they don't), and an
 *    entry that says "Renamed: `old` to `new`" is one migrate can write by itself.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "project.h"
#include "update.h"

#define PIN_FILE "janus-version.txt"
#define PIN_LIMIT 64
/* Set for the pinned version's janus, which then runs the command itself whatever it finds. */
#define PINNED_ENV "JANUS_PINNED"

/* This computer's files of a project, which the template has as <name>.in. */
#define PRESETS "CMakeUserPresets.json"
static const char *const machine_files[] = { PRESETS, ".vscode/settings.json", ".mcp.json" };
#define MACHINE_FILES (sizeof(machine_files) / sizeof(machine_files[0]))
/* What follows Janus's folder in the presets' toolchainFile. */
#define TOOLCHAIN_FILE "/share/janus/cmake/sh2eb-elf.cmake\""

#define TEMPLATE "share/janus/template"
#define SKILL ".claude/skills/janus"
#define CHANGELOG "share/janus/CHANGELOG.md"
#define TEXT_LIMIT ((size_t)16 << 20)	/* a source file or a header longer than this isn't one written by hand */
/* The places a name is used that are listed, and how many more there are after them. */
#define PLACES_SHOWN 8

static void say(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fputs("janus: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
}

/* ---- the version a project is pinned to ---- */

/* The project's version, or NULL when it has no janus-version.txt; *bad when it has one that names none. */
static char *read_pin(const char *project, int *bad)
{
	size_t size;
	release_version v;
	char *path = str_join(project, PIN_FILE);
	*bad = 0;
	if (!path || !path_exists(path)) { free(path); return NULL; }
	char *text = read_text(path, PIN_LIMIT, &size);
	if (text) text[strcspn(text, " \t\r\n")] = '\0';
	if (!text || version_parse(text, &v) != 0) {
		say("%s doesn't hold a version, x.y.z", path);
		free(text);
		text = NULL;
		*bad = 1;
	}
	free(path);
	return text;
}

int run_pinned(const char *root, const char *project, int argc, char **argv, int *rc)
{
	int bad, runs = 0;
	if (getenv(PINNED_ENV)) return 0;
	char *pin = read_pin(project, &bad), *here = installed_version(root), *there = NULL, *janus = NULL;
	char **args = NULL;
	*rc = 2;
	if (bad) {
		runs = 1;
	} else if (pin && here && strcmp(pin, here) != 0) {
		runs = 1;
		there = find_installed(root, pin);
		janus = there ? str_join(there, "bin/janus" PROGRAM_SUFFIX) : NULL;
		args = janus ? (char **)malloc(((size_t)argc + 1) * sizeof(*args)) : NULL;
		if (!there) {
			say("this project is on Janus %s (" PIN_FILE "), which isn't installed beside %s: janus update --version %s "
				"installs it, and janus migrate moves the project to %s", pin, root, pin, here);
		} else if (args) {
			child_end end;
			for (int i = 0; i <= argc; i++) args[i] = i < argc ? argv[i] : NULL;
			args[0] = janus;
			set_env(PINNED_ENV, "1");
			fflush(stdout);
			*rc = run_attached(args, &end);
			if (!end.started || end.crashed) {
				say("%s did not %s", janus, end.started ? "end well" : "start");
				*rc = 2;
			}
		}
	}
	free(args);
	free(janus);
	free(there);
	free(here);
	free(pin);
	return runs;
}

static int write_pin(const char *project, const char *version)
{
	char text[PIN_LIMIT], *path = str_join(project, PIN_FILE);
	int n = snprintf(text, sizeof(text), "%s\n", version);
	int rc = path && n > 0 && (size_t)n < sizeof(text) ? write_file_whole(path, text, (size_t)n) : -1;
	if (rc != 0) say("cannot write %s", path ? path : PIN_FILE);
	free(path);
	return rc;
}

/* ---- this computer's files ---- */

/* The folder of the Janus a CMakeUserPresets.json names, as it is written there; NULL when it names none. */
static char *presets_root(const char *text)
{
	const char *end = strstr(text, TOOLCHAIN_FILE), *start = end;
	if (!end) return NULL;
	while (start > text && start[-1] != '"') {
		/* A path written with escapes isn't one janus new wrote. */
		if (*--start == '\\' || *start == '\n') return NULL;
	}
	size_t n = (size_t)(end - start);
	char *root = n ? (char *)malloc(n + 1) : NULL;
	if (root) {
		memcpy(root, start, n);
		root[n] = '\0';
	}
	return root;
}

/* A text with each <from> that is a whole folder's path made <to>; NULL when there is no memory. */
static char *replace_root(const char *text, const char *from, const char *to, int *count)
{
	size_t f = strlen(from), t = strlen(to), n = strlen(text), room = n + 1;
	*count = 0;
	for (const char *p = text; (p = strstr(p, from)) != NULL; p += f) {
		if (t > f && room > (size_t)-1 - (t - f)) return NULL;
		if (t > f) room += t - f;
	}
	char *out = (char *)malloc(room), *at = out;
	const char *p = text;
	while (out && *p) {
		if (strncmp(p, from, f) == 0 && (p[f] == '/' || p[f] == '"')) {
			memcpy(at, to, t);
			at += t;
			p += f;
			(*count)++;
		} else {
			*at++ = *p++;
		}
	}
	if (out) *at = '\0';
	return out;
}

static int make_parent(const char *path)
{
	char *folder = str_dup(path);
	char *slash = folder ? strrchr(folder, '/') : NULL;
	int rc = folder ? 0 : -1;
	if (slash) {
		*slash = '\0';
		if (*folder && !path_is_dir(folder)) rc = make_parent(folder) == 0 ? make_dir(folder) : -1;
	}
	free(folder);
	return rc;
}

/* Writes one of this computer's files from the template, for a project that came without it (a clone). */
static int render_machine_file(const char *project, const char *root, const char *file, const char *path)
{
	size_t n = strlen(file) + sizeof(TEMPLATE "/.in"), size = 0, out_size = 0;
	char *rel = (char *)malloc(n), *from = NULL, *whole = absolute_path(project), *name = NULL;
	unsigned char *src = NULL, *out = NULL;
	int rc = -1;
	if (rel) {
		snprintf(rel, n, TEMPLATE "/%s.in", file);
		from = str_join(root, rel);
	}
	if (whole) {
		strip_trailing_sep(whole);
		name = last_component(whole);
	}
	src = from ? read_file(from, &size) : NULL;
	if (!src) say("cannot read %s", from ? from : file);
	else if (name && render_in_file(src, size, name, name, root, from, &out, &out_size) == 0 && make_parent(path) == 0)
		rc = write_file_whole(path, out, out_size);
	if (src && rc != 0) say("cannot write %s", path);
	free(rel); free(from); free(whole); free(name); free(src); free(out);
	return rc;
}

/* Points this computer's files at the Janus in <root>. 0, or -1 with the reason said. */
static int point_at(const char *project, const char *root, int dry_run)
{
	size_t size;
	char *path = str_join(project, PRESETS), *text = path ? read_text(path, TEXT_LIMIT, &size) : NULL;
	char *old = text ? presets_root(text) : NULL;
	int rc = 0;
	if (text && !old) {
		say("%s names no Janus as janus new writes it: point its toolchainFile at %s/share/janus/cmake/sh2eb-elf.cmake",
			path, root);
		rc = -1;
	}
	free(path);
	free(text);
	for (size_t i = 0; i < MACHINE_FILES && rc == 0; i++) {
		int count = 0;
		path = str_join(project, machine_files[i]);
		if (!path) { rc = -1; break; }
		if (path_exists(path)) {
			text = read_text(path, TEXT_LIMIT, &size);
			char *out = text && old ? replace_root(text, old, root, &count) : NULL;
			if (!text) { say("cannot read %s", path); rc = -1; }
			else if (count && strcmp(text, out) != 0) {
				printf("  %s\n", machine_files[i]);
				if (!dry_run && write_file_whole(path, out, strlen(out)) != 0) { say("cannot write %s", path); rc = -1; }
			}
			free(out);
			free(text);
		} else {
			printf("  %s (new)\n", machine_files[i]);
			if (!dry_run) rc = render_machine_file(project, root, machine_files[i], path);
		}
		free(path);
	}
	free(old);
	return rc;
}

static int is_project(const char *project)
{
	char *path = str_join(project, "CMakeLists.txt");
	int is = path && path_exists(path);
	if (!is) say("no CMakeLists.txt in %s: is it a project's folder?", project);
	free(path);
	return is;
}

/* janus pin [<version>] [<project folder>] */
int cmd_pin(const char *root, int argc, char **argv)
{
	const char *project = NULL, *asked = NULL;
	release_version v;
	for (int i = 2; i < argc; i++) {
		if (argv[i][0] == '-' && argv[i][1]) { say("unknown option %s", argv[i]); return 2; }
		if (!asked && !project && version_parse(argv[i], &v) == 0) asked = argv[i];
		else if (!project) project = argv[i];
		else { say("too many arguments"); return 2; }
	}
	if (!project) project = ".";
	if (!is_project(project)) return 1;
	int bad = 0, rc = 1;
	char *version = asked ? str_dup(asked) : read_pin(project, &bad), *here = installed_version(root), *there = NULL;
	if (bad) goto out;
	if (!version) {
		say("%s has no " PIN_FILE ": say which version, janus pin <x.y.z>", project);
		goto out;
	}
	if (!here) goto out;
	there = strcmp(version, here) == 0 ? str_dup(root) : find_installed(root, version);
	if (!there) {
		say("Janus %s isn't installed: janus update --version %s", version, version);
		goto out;
	}
	printf("Janus %s, in %s:\n", version, there);
	if (point_at(project, there, 0) != 0 || write_pin(project, version) != 0) goto out;
	printf("  " PIN_FILE "\n\nBuild it from the start: cmake --fresh --preset saturn, then cmake --build --preset saturn\n");
	rc = 0;
out:
	free(version);
	free(here);
	free(there);
	return rc;
}

/* ---- what changed between two versions ---- */

/* An entry of the changelog, a name one has between backquotes, and a pair it says is a rename. */
typedef struct {
	const char *text;
	size_t size;
	int used, gone;	/* the project has one of its names; and one that isn't in the new version */
} change_entry;

typedef struct {
	const char *file;	/* owned by changes.files */
	long line;
} place;

typedef struct {
	const char *text;
	size_t size;
	int field;	/* `type.name`: a use is after a '.' or a '->' */
	size_t entry;
	int in_new, in_old;
	place shown[PLACES_SHOWN];
	size_t uses;
} change_name;

typedef struct {
	const char *from, *to;
	size_t from_size, to_size;
} change_rename;

typedef struct {
	change_entry *entry;
	size_t entries, entry_room;
	change_name *name;
	size_t names, name_room;
	change_rename *rename;
	size_t renames, rename_room;
	char **file;	/* the paths the places name */
	size_t files, file_room;
	int error;
} changes;

/* Room for one more of an array's items; what it returns is the array, NULL with c->error set. */
static void *one_more(changes *c, void *items, size_t count, size_t *room, size_t size)
{
	if (count < *room) return items;
	size_t more = *room ? *room * 2 : 32;
	void *bigger = more <= (size_t)-1 / size ? realloc(items, more * size) : NULL;
	if (!bigger) { c->error = 1; return items; }
	*room = more;
	return bigger;
}

static void free_changes(changes *c)
{
	for (size_t i = 0; i < c->files; i++) free(c->file[i]);
	free(c->file);
	free(c->entry);
	free(c->name);
	free(c->rename);
	memset(c, 0, sizeof(*c));
}

static int word_start(char ch)
{
	return isalpha((unsigned char)ch) || ch == '_';
}

static int word_char(char ch)
{
	return isalnum((unsigned char)ch) || ch == '_';
}

static size_t word_length(const char *p, const char *end)
{
	size_t n = 0;
	if (p < end && word_start(*p))
		while (p + n < end && word_char(p[n])) n++;
	return n;
}

/* A code span: `name`, `name()`, `struct name`, `type.field`, `.field`. Anything else names nothing to look for. */
static void add_span(changes *c, const char *p, const char *end)
{
	static const char *const kinds[] = { "struct ", "union ", "enum " };
	int field = 0;
	const char *paren = memchr(p, '(', (size_t)(end - p));
	if (paren) end = paren;
	for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
		size_t n = strlen(kinds[i]);
		if ((size_t)(end - p) > n && memcmp(p, kinds[i], n) == 0) p += n;
	}
	size_t n = word_length(p, end);
	while (p + n < end && p[n] == '.') {
		p += n + 1;
		field = 1;
		n = word_length(p, end);
	}
	if (n == 0 || p + n != end) return;
	change_name *items = (change_name *)one_more(c, c->name, c->names, &c->name_room, sizeof(*c->name));
	c->name = items;
	if (c->error) return;
	change_name *name = &c->name[c->names++];
	memset(name, 0, sizeof(*name));
	name->text = p;
	name->size = n;
	name->field = field;
	name->entry = c->entries - 1;
}

/* The word between backquotes at p, past any blank before it; NULL when that isn't what is there. */
static const char *quoted_word(const char **p, const char *end, size_t *size)
{
	while (*p < end && isspace((unsigned char)**p)) (*p)++;
	if (*p == end || **p != '`') return NULL;
	const char *word = *p + 1;
	*size = word_length(word, end);
	if (*size == 0 || word + *size == end || word[*size] != '`') return NULL;
	*p = word + *size + 1;
	return word;
}

static void add_entry(changes *c, const char *text, const char *end)
{
	static const char mark[] = "Renamed:";
	c->entry = (change_entry *)one_more(c, c->entry, c->entries, &c->entry_room, sizeof(*c->entry));
	if (c->error) return;
	change_entry *entry = &c->entry[c->entries++];
	memset(entry, 0, sizeof(*entry));
	entry->text = text;
	entry->size = (size_t)(end - text);
	for (const char *p = text; p < end;) {
		const char *open = memchr(p, '`', (size_t)(end - p));
		const char *close = open && open + 1 < end ? memchr(open + 1, '`', (size_t)(end - open - 1)) : NULL;
		if (!close) break;
		add_span(c, open + 1, close);
		p = close + 1;
	}
	for (const char *p = text; (size_t)(end - p) >= sizeof(mark) - 1; p++) {
		if (memcmp(p, mark, sizeof(mark) - 1) != 0) continue;
		change_rename r;
		const char *at = p + sizeof(mark) - 1;
		r.from = quoted_word(&at, end, &r.from_size);
		if (!r.from) continue;
		while (at < end && isspace((unsigned char)*at)) at++;
		if (end - at < 2 || memcmp(at, "to", 2) != 0) continue;
		at += 2;
		r.to = quoted_word(&at, end, &r.to_size);
		if (!r.to) continue;
		c->rename = (change_rename *)one_more(c, c->rename, c->renames, &c->rename_room, sizeof(*c->rename));
		if (c->error) return;
		c->rename[c->renames++] = r;
	}
}

/* A release's Changed and Removed sections, entry by entry: "- " at a line's start opens one. */
static void read_release(const char *heading, size_t heading_size, const char *body, size_t body_size, void *user)
{
	changes *c = (changes *)user;
	const char *end = body + body_size, *entry = NULL;
	int wanted = 0;
	(void)heading;
	(void)heading_size;
	for (const char *line = body; line <= end && !c->error;) {
		int stop = line == end || *line == '#' || (end - line >= 2 && memcmp(line, "- ", 2) == 0);
		if (stop && entry) {
			add_entry(c, entry, line);
			entry = NULL;
		}
		if (line == end) break;
		if (*line == '#') {
			static const char changed[] = "### Changed", removed[] = "### Removed";
			wanted = ((size_t)(end - line) >= sizeof(changed) - 1 && memcmp(line, changed, sizeof(changed) - 1) == 0)
				|| ((size_t)(end - line) >= sizeof(removed) - 1 && memcmp(line, removed, sizeof(removed) - 1) == 0);
		} else if (stop && wanted) {
			entry = line;
		}
		const char *next = memchr(line, '\n', (size_t)(end - line));
		line = next ? next + 1 : end;
	}
}

/* ---- the files ---- */

typedef void (*walk_cb)(const char *rel, const char *path, void *user);

typedef struct {
	const char *base, *rel;
	int hidden;	/* go into folders that start with '.' too */
	walk_cb cb;
	void *user;
} walk_ctx;

static int walk_entry(const char *name, int is_dir, void *user);

/* Every file under base/rel, links left out. */
static void walk(const char *base, const char *rel, int hidden, walk_cb cb, void *user)
{
	walk_ctx c = { base, rel, hidden, cb, user };
	char *path = *rel ? str_join(base, rel) : str_dup(base);
	if (path) list_dir(path, walk_entry, &c);
	free(path);
}

static int walk_entry(const char *name, int is_dir, void *user)
{
	walk_ctx *c = (walk_ctx *)user;
	(void)is_dir;
	char *rel = *c->rel ? str_join(c->rel, name) : str_dup(name), *path = rel ? str_join(c->base, rel) : NULL;
	int type = path ? path_type(path) : 0;
	if (type == 'd') {
		/* build/ is what the build writes; .git and the like aren't the project's sources. */
		if (c->hidden || (*name != '.' && strcmp(name, "build") != 0)) walk(c->base, rel, c->hidden, c->cb, c->user);
	} else if (type == 'f') {
		c->cb(rel, path, c->user);
	}
	free(rel);
	free(path);
	return 0;
}

enum { NOT_SOURCE, C_SOURCE, CMAKE_SOURCE };

static int source_kind(const char *rel)
{
	static const char *const c_ends[] = { ".c", ".h", ".cc", ".cpp", ".cxx", ".hh", ".hpp", ".hxx", ".inc", ".inl" };
	const char *name = strrchr(rel, '/');
	name = name ? name + 1 : rel;
	const char *dot = strrchr(name, '.');
	if (strcmp(name, "CMakeLists.txt") == 0 || (dot && strcmp(dot, ".cmake") == 0)) return CMAKE_SOURCE;
	for (size_t i = 0; dot && i < sizeof(c_ends) / sizeof(c_ends[0]); i++)
		if (strcmp(dot, c_ends[i]) == 0) return C_SOURCE;
	return NOT_SOURCE;
}

/* Past what is no code at p: a comment or a quoted text. p itself when it is code. */
static const char *skip_not_code(const char *p, const char *end, int kind)
{
	if (kind == CMAKE_SOURCE) {
		if (*p != '#') return p;
		while (p < end && *p != '\n') p++;
		return p;
	}
	if (*p == '/' && p + 1 < end && p[1] == '/') {
		while (p < end && *p != '\n') p++;
	} else if (*p == '/' && p + 1 < end && p[1] == '*') {
		p += 2;
		while (p < end && !(*p == '*' && p + 1 < end && p[1] == '/')) p++;
		p = end - p >= 2 ? p + 2 : end;
	} else if (*p == '"' || *p == '\'') {
		char quote = *p++;
		/* To the line's end at most: an apostrophe in an #error's words opens nothing. */
		while (p < end && *p != quote && *p != '\n') p += *p == '\\' && p + 1 < end ? 2 : 1;
		if (p < end && *p == quote) p++;
	}
	return p;
}

typedef struct {
	changes *c;
	int renames;	/* count and write them */
	int dry_run;
	size_t renamed, failed;
	int in_new;	/* reading headers: the new version's or the old's */
} scan_ctx;

/* The output of a rewritten file. */
typedef struct {
	char *text;
	size_t size, room;
	int error;
} buffer;

static void put(buffer *b, const char *text, size_t n)
{
	if (b->error) return;
	if (n > b->room - b->size) {
		size_t need = b->size + n, room = b->room > (size_t)-1 / 2 ? 0 : b->room * 2;
		if (need < b->size) { b->error = 1; return; }
		if (room < need) room = need;
		char *bigger = (char *)realloc(b->text, room);
		if (!bigger) { b->error = 1; return; }
		b->text = bigger;
		b->room = room;
	}
	memcpy(b->text + b->size, text, n);
	b->size += n;
}

static void scan_source(const char *rel, const char *path, void *user)
{
	scan_ctx *s = (scan_ctx *)user;
	changes *c = s->c;
	int kind = source_kind(rel), renamed = 0;
	size_t size;
	if (kind == NOT_SOURCE || c->error) return;
	char *text = read_text(path, TEXT_LIMIT, &size), *file = NULL;
	if (!text) { say("cannot read %s: not looked at", path); s->failed++; return; }
	buffer out = { NULL, 0, 0, 0 };
	const char *end = text + size, *p = text, *before = "";
	long line = 1;
	while (p < end && !c->error) {
		const char *q = skip_not_code(p, end, kind);
		size_t n = q != p ? (size_t)(q - p) : word_length(p, end);
		if (q == p && n) {
			int is_field = kind == C_SOURCE && (*before == '.' || *before == '>');
			for (size_t i = 0; i < c->names; i++) {
				change_name *name = &c->name[i];
				if (name->size != n || memcmp(name->text, p, n) != 0 || name->field != is_field) continue;
				if (!file) {
					c->file = (char **)one_more(c, c->file, c->files, &c->file_room, sizeof(*c->file));
					file = c->error ? NULL : str_dup(rel);
					if (!file) { c->error = 1; break; }
					c->file[c->files++] = file;
				}
				if (name->uses < PLACES_SHOWN) {
					name->shown[name->uses].file = file;
					name->shown[name->uses].line = line;
				}
				name->uses++;
			}
			const change_rename *r = NULL;
			for (size_t i = 0; i < c->renames && !is_field && !r; i++)
				if (c->rename[i].from_size == n && memcmp(c->rename[i].from, p, n) == 0) r = &c->rename[i];
			if (r) {
				printf("  %s:%ld: %.*s is now %.*s\n", rel, line, (int)n, p, (int)r->to_size, r->to);
				put(&out, r->to, r->to_size);
				renamed++;
			} else {
				put(&out, p, n);
			}
			before = p + n - 1;
			p += n;
			continue;
		}
		if (n == 0) {
			/* A number takes its letters with it (0x10u); any other character is itself. */
			n = 1;
			if (isdigit((unsigned char)*p)) while (p + n < end && word_char(p[n])) n++;
			if (!isspace((unsigned char)*p)) before = p;
			/* "->" and nothing else that ends in '>': a > b isn't a field. */
			if (*p == '>' && (p == text || p[-1] != '-')) before = "";
		}
		for (size_t i = 0; i < n; i++) line += p[i] == '\n';
		put(&out, p, n);
		p += n;
	}
	if (renamed) {
		s->renamed += (size_t)renamed;
		if (out.error || (!s->dry_run && write_file_whole(path, out.text, out.size) != 0)) {
			say("cannot write %s", path);
			s->failed++;
		}
	}
	free(out.text);
	free(text);
}

/* Which of the names an installed version still has: in its headers, or in its CMake files. */
static void scan_installed(const char *rel, const char *path, void *user)
{
	scan_ctx *s = (scan_ctx *)user;
	size_t size;
	if (source_kind(rel) == NOT_SOURCE) return;
	char *text = read_text(path, TEXT_LIMIT, &size);
	if (!text) return;
	const char *end = text + size;
	for (const char *p = text; p < end;) {
		size_t n = word_length(p, end);
		for (size_t i = 0; n && i < s->c->names; i++) {
			change_name *name = &s->c->name[i];
			if (name->uses && name->size == n && memcmp(name->text, p, n) == 0) *(s->in_new ? &name->in_new : &name->in_old) = 1;
		}
		if (n == 0) {
			n = 1;
			if (isdigit((unsigned char)*p)) while (p + n < end && word_char(p[n])) n++;
		}
		p += n;
	}
	free(text);
}

static void scan_version(changes *c, const char *root, int in_new)
{
	static const char *const places[] = { "sh2eb-elf/include", "share/janus/cmake" };
	scan_ctx s = { c, 0, 0, 0, 0, in_new };
	for (size_t i = 0; i < sizeof(places) / sizeof(places[0]); i++) {
		char *path = str_join(root, places[i]);
		if (path && path_is_dir(path)) walk(path, "", 1, scan_installed, &s);
		free(path);
	}
}

/* ---- the agent skill ---- */

typedef struct {
	const char *project, *old;	/* the project's skill; the old version's, NULL when it isn't installed */
	int dry_run, failed;
} skill_ctx;

static int same_file(const char *a, const char *b)
{
	size_t na = 0, nb = 0;
	unsigned char *x = read_file(a, &na), *y = read_file(b, &nb);
	int same = x && y && na == nb && memcmp(x, y, na) == 0;
	free(x);
	free(y);
	return same;
}

/* A file of the new version's skill: put in the project when the project's is the old version's as it came. One the
   project's people changed, or took out, is theirs. */
static void bring_skill(const char *rel, const char *path, void *user)
{
	skill_ctx *s = (skill_ctx *)user;
	char *mine = str_join(s->project, rel), *old = s->old ? str_join(s->old, rel) : NULL;
	int there = mine && path_exists(mine), had = old && path_exists(old);
	if (!mine || (there && same_file(mine, path)) || (!there && had)) {
		/* the new one already, or taken out */
	} else if (there && !(had && same_file(mine, old))) {
		printf("  " SKILL "/%s left as it is: %s\n", rel, s->old ? "it was changed here" : "the version it came from isn't installed");
	} else {
		printf("  " SKILL "/%s\n", rel);
		if (!s->dry_run && (make_parent(mine) != 0 || copy_file(path, mine) != 0)) { say("cannot write %s", mine); s->failed = 1; }
	}
	free(mine);
	free(old);
}

/* ---- janus migrate ---- */

static void print_entry(const change_entry *e)
{
	printf("\n  ");
	for (size_t i = 0; i < e->size; i++) {
		unsigned char ch = (unsigned char)e->text[i];
		if (ch == '\n') { if (i + 1 < e->size && e->text[i + 1] != '\n') printf("\n  "); }
		else if (ch == '\t' || (ch >= 0x20 && ch != 0x7F)) putchar(ch);
	}
	putchar('\n');
}

static void print_uses(const changes *c, size_t entry, int gone)
{
	for (size_t i = 0; i < c->names; i++) {
		const change_name *n = &c->name[i];
		if (n->entry != entry || !n->uses || (gone && n->in_new)) continue;
		int again = 0;
		for (size_t j = 0; j < i; j++)
			again |= c->name[j].entry == entry && c->name[j].size == n->size && c->name[j].field == n->field
				&& memcmp(c->name[j].text, n->text, n->size) == 0;
		if (again) continue;
		printf("    %.*s:", (int)n->size, n->text);
		for (size_t k = 0; k < n->uses && k < PLACES_SHOWN; k++) printf(" %s:%ld", n->shown[k].file, n->shown[k].line);
		if (n->uses > PLACES_SHOWN) printf(" and %zu more", n->uses - PLACES_SHOWN);
		putchar('\n');
	}
}

static int is_renamed(const changes *c, const change_name *n)
{
	for (size_t i = 0; i < c->renames && !n->field; i++)
		if (c->rename[i].from_size == n->size && memcmp(c->rename[i].from, n->text, n->size) == 0) return 1;
	return 0;
}

/* The version a project with no janus-version.txt was made with (0.1.0's have none): the one its presets name. */
static char *presets_version(const char *project)
{
	size_t size;
	char *path = str_join(project, PRESETS), *text = path ? read_text(path, TEXT_LIMIT, &size) : NULL;
	char *root = text ? presets_root(text) : NULL, *manifest = root ? str_join(root, "MANIFEST.json") : NULL;
	char *version = manifest && path_exists(manifest) ? installed_version(root) : NULL;
	free(path);
	free(text);
	free(root);
	free(manifest);
	return version;
}

/* janus migrate [<project folder>] [--from <version>] [--dry-run]: the project onto this janus's version. */
int cmd_migrate(const char *root, int argc, char **argv)
{
	const char *project = NULL, *from_arg = NULL;
	int dry_run = 0, bad = 0, rc = 1;
	release_version v, w;
	for (int i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--dry-run") == 0) dry_run = 1;
		else if (strcmp(argv[i], "--from") == 0) {
			if (i + 1 >= argc || version_parse(argv[i + 1], &v) != 0) { say("--from takes a version, x.y.z"); return 2; }
			from_arg = argv[++i];
		} else if (argv[i][0] == '-' && argv[i][1]) { say("unknown option %s", argv[i]); return 2; }
		else if (!project) project = argv[i];
		else { say("too many arguments"); return 2; }
	}
	if (!project) project = ".";
	if (!is_project(project)) return 1;

	changes c;
	memset(&c, 0, sizeof(c));
	size_t size;
	char *to = installed_version(root), *from = from_arg ? str_dup(from_arg) : read_pin(project, &bad), *old = NULL;
	char *log_path = str_join(root, CHANGELOG), *log = NULL, *skill = NULL, *new_skill = NULL, *old_skill = NULL;
	if (bad || !to || !log_path) goto out;
	if (!from) from = presets_version(project);
	if (!from) {
		say("%s doesn't say which version it was made with (no " PIN_FILE "): give it with --from <x.y.z>", project);
		goto out;
	}
	if (version_parse(from, &v) != 0 || version_parse(to, &w) != 0) goto out;
	int order = version_compare(&v, &w);
	if (order > 0) {
		say("the project is on Janus %s, newer than this one, %s: janus pin %s goes back, changing no source", from, to, to);
		goto out;
	}
	printf("Janus %s -> %s%s\n", from, to, dry_run ? " (--dry-run: nothing is written)" : "");
	old = strcmp(from, to) == 0 ? str_dup(root) : find_installed(root, from);

	/* The sources: what a rename in the changelog lets be written, and what is left for whoever wrote them. */
	if (order < 0) {
		log = read_text(log_path, TEXT_LIMIT, &size);
		if (!log) { say("cannot read %s", log_path); goto out; }
		changelog_between(log, from, to, read_release, &c);
		scan_ctx s = { &c, 1, dry_run, 0, 0, 0 };
		if (!c.error) walk(project, "", 0, scan_source, &s);
		if (!c.error) {
			scan_version(&c, root, 1);
			if (old) scan_version(&c, old, 0);
		}
		if (c.error) { say("no memory"); goto out; }
		if (s.failed) goto out;
		size_t gone = 0, changed = 0;
		for (size_t i = 0; i < c.names; i++) {
			change_name *n = &c.name[i];
			if (!n->uses || is_renamed(&c, n)) { n->uses = 0; continue; }
			/* Neither version has it: a word of the entry the project uses for something of its own. */
			if (!n->in_new && old && !n->in_old) { n->uses = 0; continue; }
			c.entry[n->entry].used = 1;
			if (!n->in_new) c.entry[n->entry].gone = 1;
		}
		for (size_t i = 0; i < c.entries; i++) {
			gone += c.entry[i].gone != 0;
			changed += c.entry[i].used && !c.entry[i].gone;
		}
		if (gone) printf("\nTo change by hand, since Janus %s doesn't have these names:\n", to);
		for (size_t i = 0; i < c.entries; i++) {
			if (!c.entry[i].gone) continue;
			print_entry(&c.entry[i]);
			print_uses(&c, i, 1);
		}
		if (changed) printf("\nStill there, but not as it was: the project uses these, and it builds with them.\n");
		for (size_t i = 0; i < c.entries; i++) {
			if (!c.entry[i].used || c.entry[i].gone) continue;
			print_entry(&c.entry[i]);
			print_uses(&c, i, 0);
		}
		printf("\n%zu names written anew, %zu changes to make by hand, %zu to read.\n", s.renamed, gone, changed);
	}

	/* The files that came from Janus, and last the version: cut before it, the project is still on the old one and
	   migrate starts again. */
	printf("\nFiles:\n");
	skill = str_join(project, SKILL);
	new_skill = str_join(root, TEMPLATE "/" SKILL);
	old_skill = old ? str_join(old, TEMPLATE "/" SKILL) : NULL;
	if (skill && new_skill && path_is_dir(skill)) {
		skill_ctx s = { skill, old_skill, dry_run, 0 };
		walk(new_skill, "", 1, bring_skill, &s);
		if (s.failed) goto out;
	}
	if (point_at(project, root, dry_run) != 0) goto out;
	printf("  " PIN_FILE "\n");
	if (dry_run) { rc = 0; goto out; }
	if (write_pin(project, to) != 0) goto out;
	printf("\nBuild it from the start: cmake --fresh --preset saturn, then cmake --build --preset saturn\n");
	rc = 0;
out:
	free_changes(&c);
	free(to); free(from); free(old); free(log_path); free(log); free(skill); free(new_skill); free(old_skill);
	return rc;
}
