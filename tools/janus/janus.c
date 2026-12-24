/**
 *    Name:         janus.c
 *    Description:  The SDK's command line: janus new makes a project from the installed template, janus add adds an optional library to one,
 *                  janus check runs a project's disc in the headless and checks its last frame (#658), janus framecheck is that check
 *                  alone, which sdk/tests/framecheck.py runs, janus run runs the disc in the headless, serves it to gdb or
 *                  serves the headless's MCP tools, with the headless and the BIOS emulator.ini names (#45), or opens it in
 *                  chevoz's window (#739).
 *    Version:      0.6.0
 *    Created:      18-11-2026
 *    Modified:     24-12-2026 (0.6.0: framecheck --report, #690), 21-12-2026 (0.5.0: new --2d, a project with a sprite and the pad; run --input; @JANUS_CMAKE@, the package's cmake in a project's editor settings, #20), 18-12-2026 (0.4.3: a child that crashes is "stopped with 0xC0000005" or "signal 11", not "did not
 *                  start", #888), 17-12-2026 (0.4.2: check runs when the expected png isn't there yet and leaves the frame to
 *                  --accept, #860), 14-12-2026 (0.4.1: run --window needs only chevoz, not the headless, #771), 13-12-2026 (0.4.0:
 *                  run --window, chevoz with the disc, #739; --version names the SDK's version too, #737), 12-12-2026
 *                  (the package's headless in bin/, #657; 0.3.0: run, #45; 0.2.0: check and framecheck, #658),
 *                  26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#endif

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <spawn.h>
extern char **environ;
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>

#include "framecheck.h"
#include "cJSON.h"
#include "stb_image.h"

/* janus --version prints this tool's version, the one in this file's header, and the SDK's it came with (#737): a
 * newcomer reads which SDK they installed, as the package's name says it. The SDK's comes from sdk/CMakeLists.txt's
 * project(janus VERSION ...), which tools/CMakeLists.txt passes in. */
#define JANUS_TOOL_VERSION "0.5.0"
#ifndef JANUS_SDK_VERSION
#error "JANUS_SDK_VERSION: tools/CMakeLists.txt defines it from sdk/CMakeLists.txt's project(janus VERSION ...) (#737)"
#endif

/* ---- string helpers ---- */

static char *str_dup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = (char *)malloc(n);
	if (p) memcpy(p, s, n);
	return p;
}

static char *str_join(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b);
	char *p = (char *)malloc(la + lb + 2);
	if (!p) return NULL;
	memcpy(p, a, la);
	p[la] = '/';
	memcpy(p + la + 1, b, lb + 1);
	return p;
}

static void strip_trailing_sep(char *s)
{
	size_t len = strlen(s);
	while (len > 0 && (s[len - 1] == '/' || s[len - 1] == '\\')) {
		s[len - 1] = '\0';
		len--;
	}
}

static char *last_component(const char *path)
{
	const char *p = path + strlen(path) - 1;
	while (p > path) {
		if (*p == '/' || *p == '\\') break;
		p--;
	}
	if (*p == '/' || *p == '\\') p++;
	return str_dup(p);
}

static char *to_upper_ascii(const char *s)
{
	char *p = str_dup(s);
	if (!p) return NULL;
	for (char *c = p; *c; c++) {
		if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
	}
	return p;
}

/* ---- platform layer: one small function per OS call so the rest is portable ---- */

#ifdef _WIN32

static int utf8_to_wide(const char *utf8, wchar_t **out)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
	if (n <= 0) return -1;
	wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
	if (!w) return -1;
	MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n);
	*out = w;
	return 0;
}

static int path_is_dir(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return 0;
	DWORD a = GetFileAttributesW(w);
	free(w);
	return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int path_exists(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return 0;
	DWORD a = GetFileAttributesW(w);
	free(w);
	return a != INVALID_FILE_ATTRIBUTES;
}

static int make_dir(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return -1;
	int ok = CreateDirectoryW(w, NULL) ? 0 : -1;
	free(w);
	return ok;
}

static FILE *open_rb(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return NULL;
	FILE *f = _wfopen(w, L"rb");
	free(w);
	return f;
}

static FILE *open_wb(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return NULL;
	FILE *f = _wfopen(w, L"wb");
	free(w);
	return f;
}

typedef int (*dir_cb)(const char *name, int is_dir, void *user);

static int list_dir(const char *path, dir_cb cb, void *user)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return -1;

	/* The path, "\*" and the terminator: wlen + 3. With wlen + 2 the terminator went one character past the
	   buffer, which corrupted the heap when the block had no slack after it, so whether janus new crashed
	   depended on the installed Janus's path length (#201: a 77-character prefix, and every fourth length). */
	size_t wlen = wcslen(w);
	wchar_t *pat = (wchar_t *)malloc((wlen + 3) * sizeof(wchar_t));
	if (!pat) { free(w); return -1; }
	wcscpy(pat, w);
	wcscat(pat, L"\\*");
	free(w);

	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(pat, &fd);
	free(pat);
	if (h == INVALID_HANDLE_VALUE) return -1;

	int ret = 0;
	do {
		if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
		int is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
		int nlen = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, NULL, 0, NULL, NULL);
		if (nlen <= 0) { ret = -1; break; }
		char *name = (char *)malloc((size_t)nlen);
		if (!name) { ret = -1; break; }
		WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, nlen, NULL, NULL);
		if (cb(name, is_dir, user) != 0) {
			free(name);
			break;
		}
		free(name);
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return ret;
}

static char *get_exe_path(void)
{
	DWORD size = 1024;
	for (;;) {
		wchar_t *w = (wchar_t *)malloc(size * sizeof(wchar_t));
		if (!w) return NULL;
		DWORD n = GetModuleFileNameW(NULL, w, size);
		if (n > 0 && n < size) {
			int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
			if (len <= 0) { free(w); return NULL; }
			char *utf8 = (char *)malloc((size_t)len);
			if (!utf8) { free(w); return NULL; }
			WideCharToMultiByte(CP_UTF8, 0, w, -1, utf8, len, NULL, NULL);
			free(w);
			return utf8;
		}
		free(w);
		size *= 2;
	}
}

#else /* POSIX */

static int path_is_dir(const char *path)
{
	struct stat st;
	if (stat(path, &st) != 0) return 0;
	return S_ISDIR(st.st_mode);
}

static int path_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

static int make_dir(const char *path)
{
	return mkdir(path, 0777);
}

static FILE *open_rb(const char *path)
{
	return fopen(path, "rb");
}

static FILE *open_wb(const char *path)
{
	return fopen(path, "wb");
}

typedef int (*dir_cb)(const char *name, int is_dir, void *user);

static int list_dir(const char *path, dir_cb cb, void *user)
{
	DIR *d = opendir(path);
	if (!d) return -1;
	int ret = 0;
	struct dirent *ent;
	while ((ent = readdir(d)) != NULL) {
		if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
		char *full = str_join(path, ent->d_name);
		if (!full) { ret = -1; break; }
		int is_dir = 0;
		struct stat st;
		if (stat(full, &st) == 0) is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
		free(full);
		if (cb(ent->d_name, is_dir, user) != 0) break;
	}
	closedir(d);
	return ret;
}

static char *get_exe_path(void)
{
#ifdef __APPLE__
	char *buf = NULL;
	uint32_t size = 0;
	/* First call with NULL buffer only retrieves the required size; its return value is ignored. */
	(void)_NSGetExecutablePath(NULL, &size);
	if (size == 0) return NULL;
	buf = (char *)malloc(size);
	if (!buf) return NULL;
	if (_NSGetExecutablePath(buf, &size) != 0) { free(buf); return NULL; }
	char *resolved = realpath(buf, NULL);
	free(buf);
	return resolved;
#else
	return realpath("/proc/self/exe", NULL);
#endif
}

#endif

/* ---- read a whole file into a malloc'd buffer ---- */

static unsigned char *read_file(const char *path, size_t *out_size)
{
	FILE *f = open_rb(path);
	if (!f) return NULL;

	if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
	long sz = ftell(f);
	if (sz < 0) { fclose(f); return NULL; }
	rewind(f);

	unsigned char *buf = (unsigned char *)malloc((size_t)sz + 1);
	if (!buf) { fclose(f); return NULL; }

	size_t total = 0;
	while (total < (size_t)sz) {
		size_t n = fread(buf + total, 1, (size_t)sz - total, f);
		if (n == 0) break;
		total += n;
	}
	fclose(f);

	if (total != (size_t)sz) { free(buf); return NULL; }
	*out_size = total;
	buf[total] = '\0';
	return buf;
}

/* ---- template collection: read every file, render tokens, hold in memory ----
   Everything renders before anything is written, so a bad token leaves no files behind. */

typedef struct {
	char *rel_path;
	unsigned char *data;
	size_t size;
} tpl_entry;

typedef struct {
	const char *template_root;
	const char *project_name;
	const char *title;
	const char *root_text;
	tpl_entry *files;
	size_t nfiles;
	size_t capfiles;
	int error;
	char *rel_dir; /* current relative directory being listed, empty at top level */
} collect_ctx;

/* Makes room for `need` more bytes beyond position `pos`. Doubles capacity, or grows to fit. */
static int ensure_space(unsigned char **buf, size_t *cap, size_t pos, size_t need)
{
	size_t total = pos + need;
	if (total <= *cap) return 0;
	size_t new_cap = *cap * 2;
	if (new_cap < total) new_cap = total;
	unsigned char *nb = (unsigned char *)realloc(*buf, new_cap);
	if (!nb) return -1;
	*buf = nb;
	*cap = new_cap;
	return 0;
}

#ifdef _WIN32
#define PROGRAM_SUFFIX ".exe"
#else
#define PROGRAM_SUFFIX ""
#endif

static int render_in_file(const unsigned char *src, size_t len,
	const char *project, const char *title,
	const char *root, const char *file_label,
	unsigned char **out, size_t *out_size)
{
	/* The output can be much larger than the input if tokens expand to long paths.
	   Start with a reasonable guess and grow as needed. */
	size_t cap = len * 2 + 256;
	unsigned char *buf = (unsigned char *)malloc(cap);
	if (!buf) {
		fprintf(stderr, "janus: memory error\n");
		return -1;
	}

	/* The cmake a project's editor tasks run: the package's beside janus, which an editor opened from the desktop's
	   menu finds without the terminal's PATH (#20), or the one on PATH when Janus was installed without it. */
	char cmake[4096];
	int cn = snprintf(cmake, sizeof cmake, "%s/bin/cmake%s", root, PROGRAM_SUFFIX);
	if (cn < 0 || (size_t)cn >= sizeof cmake || !path_exists(cmake)) strcpy(cmake, "cmake");

	size_t oi = 0;
	size_t i = 0;
	while (i < len) {
		if (src[i] != '@') {
			if (ensure_space(&buf, &cap, oi, 1) != 0) {
				free(buf);
				fprintf(stderr, "janus: memory error\n");
				return -1;
			}
			buf[oi++] = src[i];
			i++;
			continue;
		}
		/* potential token start: check for @JANUS_ */
		if (len - i < 7 || memcmp(src + i, "@JANUS_", 7) != 0) {
			if (ensure_space(&buf, &cap, oi, 1) != 0) {
				free(buf);
				fprintf(stderr, "janus: memory error\n");
				return -1;
			}
			buf[oi++] = src[i];
			i++;
			continue;
		}
		/* scan the name part: one or more of A-Z 0-9 _ */
		size_t j = i + 7;
		int valid_name = 0;
		while (j < len) {
			unsigned char c = src[j];
			if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
				valid_name = 1;
				j++;
			} else {
				break;
			}
		}
		if (!valid_name || j >= len || src[j] != '@') {
			/* not a complete token: copy the @ and move on */
			if (ensure_space(&buf, &cap, oi, 1) != 0) {
				free(buf);
				fprintf(stderr, "janus: memory error\n");
				return -1;
			}
			buf[oi++] = src[i];
			i++;
			continue;
		}
		/* complete token: extract it */
		size_t tok_len = j - i + 1;
		char *tok = (char *)malloc(tok_len + 1);
		if (!tok) {
			free(buf);
			fprintf(stderr, "janus: memory error\n");
			return -1;
		}
		memcpy(tok, src + i, tok_len);
		tok[tok_len] = '\0';

		const char *repl = NULL;
		if (strcmp(tok, "@JANUS_PROJECT@") == 0) repl = project;
		else if (strcmp(tok, "@JANUS_TITLE@") == 0) repl = title;
		else if (strcmp(tok, "@JANUS_ROOT@") == 0) repl = root;
		else if (strcmp(tok, "@JANUS_CMAKE@") == 0) repl = cmake;

		if (!repl) {
			fprintf(stderr, "janus: unknown token %s in %s\n", tok, file_label);
			free(tok);
			free(buf);
			return -1;
		}

		size_t rl = strlen(repl);
		if (ensure_space(&buf, &cap, oi, rl) != 0) {
			free(buf);
			free(tok);
			fprintf(stderr, "janus: memory error\n");
			return -1;
		}
		memcpy(buf + oi, repl, rl);
		oi += rl;
		free(tok);
		i = j + 1; /* resume after the closing @ */
	}

	*out = buf;
	*out_size = oi;
	return 0;
}

static int collect_cb(const char *name, int is_dir, void *user)
{
	collect_ctx *ctx = (collect_ctx *)user;
	if (ctx->error) return 1;

	/* build the full path to the current entry */
	char *full;
	if (ctx->rel_dir && ctx->rel_dir[0]) {
		char *rel = str_join(ctx->rel_dir, name);
		if (!rel) { ctx->error = 1; return 1; }
		full = str_join(ctx->template_root, rel);
		free(rel);
	} else {
		full = str_join(ctx->template_root, name);
	}
	if (!full) { ctx->error = 1; return 1; }

	if (is_dir) {
		/* recurse into the subdirectory, updating the relative path */
		char *new_rel;
		if (ctx->rel_dir && ctx->rel_dir[0]) {
			new_rel = str_join(ctx->rel_dir, name);
		} else {
			new_rel = str_dup(name);
		}
		if (!new_rel) {
			free(full);
			ctx->error = 1;
			return 1;
		}

		char *old_rel = ctx->rel_dir;
		ctx->rel_dir = new_rel;

		if (list_dir(full, collect_cb, user) != 0) {
			ctx->error = 1;
		}

		ctx->rel_dir = old_rel;
		free(new_rel);
		free(full);
		return ctx->error ? 1 : 0;
	}

	size_t fsize;
	unsigned char *raw = read_file(full, &fsize);
	if (!raw) {
		fprintf(stderr, "janus: cannot read %s\n", full);
		free(full);
		ctx->error = 1;
		return 1;
	}

	size_t nlen = strlen(name);
	int is_in = (nlen >= 3 && strcmp(name + nlen - 3, ".in") == 0);

	unsigned char *data;
	size_t dsize;

	if (is_in) {
		int r = render_in_file(raw, fsize, ctx->project_name, ctx->title,
		                        ctx->root_text, full, &data, &dsize);
		free(raw);
		if (r != 0) {
			/* render_in_file already printed the error */
			free(full);
			ctx->error = 1;
			return 1;
		}
	} else {
		data = raw;
		dsize = fsize;
	}

	/* build the relative path for the output, dropping .in */
	char *rel_out;
	if (ctx->rel_dir && ctx->rel_dir[0]) {
		rel_out = str_join(ctx->rel_dir, name);
	} else {
		rel_out = str_dup(name);
	}
	if (!rel_out) {
		free(data);
		free(full);
		ctx->error = 1;
		return 1;
	}

	if (is_in) {
		size_t rl = strlen(rel_out);
		if (rl >= 3 && strcmp(rel_out + rl - 3, ".in") == 0) {
			rel_out[rl - 3] = '\0';
		}
	}

	/* a file of a second template (--2d) takes the place of the first one's */
	for (size_t i = 0; i < ctx->nfiles; i++) {
		if (strcmp(ctx->files[i].rel_path, rel_out) == 0) {
			free(ctx->files[i].data);
			ctx->files[i].data = data;
			ctx->files[i].size = dsize;
			free(rel_out);
			free(full);
			return 0;
		}
	}

	if (ctx->nfiles == ctx->capfiles) {
		size_t nc = ctx->capfiles ? ctx->capfiles * 2 : 16;
		tpl_entry *nf = (tpl_entry *)realloc(ctx->files, nc * sizeof(tpl_entry));
		if (!nf) {
			fprintf(stderr, "janus: memory error\n");
			free(rel_out);
			free(data);
			free(full);
			ctx->error = 1;
			return 1;
		}
		ctx->files = nf;
		ctx->capfiles = nc;
	}

	ctx->files[ctx->nfiles].rel_path = rel_out;
	ctx->files[ctx->nfiles].data = data;
	ctx->files[ctx->nfiles].size = dsize;
	ctx->nfiles++;

	free(full);
	return 0;
}

static void free_entries(collect_ctx *ctx)
{
	for (size_t i = 0; i < ctx->nfiles; i++) {
		free(ctx->files[i].rel_path);
		free(ctx->files[i].data);
	}
	free(ctx->files);
	free(ctx->rel_dir);
}

/* ---- empty-directory probe ---- */

typedef struct { int found; } probe_ctx;

static int probe_cb(const char *name, int is_dir, void *user)
{
	(void)name; (void)is_dir;
	((probe_ctx *)user)->found = 1;
	return 1; /* stop after first entry */
}

/* ---- root resolution: the folder above the executable's directory ---- */

static char *get_root(void)
{
	char *exe = get_exe_path();
	if (!exe) return NULL;

	char *bin_dir = str_dup(exe);
	free(exe);
	if (!bin_dir) return NULL;

	char *s1 = strrchr(bin_dir, '/');
	if (!s1) s1 = strrchr(bin_dir, '\\');
	if (s1) *s1 = '\0';

	char *root = str_dup(bin_dir);
	free(bin_dir);
	if (!root) return NULL;

	char *s2 = strrchr(root, '/');
	if (!s2) s2 = strrchr(root, '\\');
	if (s2) *s2 = '\0';

	for (char *c = root; *c; c++) {
		if (*c == '\\') *c = '/';
	}
	strip_trailing_sep(root);
	return root;
}

/* ---- janus add: modify CMakeLists.txt to add a library to saturn_add_disc ---- */

/* Tokenizer for the arguments of a CMake call.
   A word is a run of non-blank characters, or a double-quoted string (to the next " not escaped by \).
   # outside quotes starts a comment to the end of the line, which holds no words.
   A keyword is an unquoted word made only of A-Z, 0-9 and _ that starts with a letter. */
typedef struct {
	size_t start; /* offset in the file of the first byte of the word */
	size_t end;   /* offset in the file of the byte after the last byte of the word */
	int quoted;   /* 1 if the word is a double-quoted string (including the quotes) */
} cmake_word;

/* Returns the number of words stored in `words`, or -1 on allocation failure. */
static int tokenize_cmake_args(const unsigned char *data, size_t arg_start, size_t arg_end,
	cmake_word **words, size_t *nwords)
{
	*words = NULL;
	*nwords = 0;

	size_t cap = 16;
	cmake_word *w = (cmake_word *)malloc(cap * sizeof(cmake_word));
	if (!w) return -1;

	size_t pos = arg_start;

	while (pos < arg_end) {
		/* skip blanks */
		while (pos < arg_end && (data[pos] == ' ' || data[pos] == '\t' || data[pos] == '\r' || data[pos] == '\n')) pos++;
		if (pos >= arg_end) break;

		if (data[pos] == '#') {
			/* comment: skip to the end of this line */
			while (pos < arg_end && data[pos] != '\n') pos++;
			if (pos < arg_end) pos++;
			continue;
		}

		if (data[pos] == '"') {
			/* start of a quoted word */
			size_t wstart = pos;
			pos++;
			while (pos < arg_end) {
				if (data[pos] == '\\') pos += 2;
				else if (data[pos] == '"') { pos++; break; }
				else pos++;
			}
			size_t wend = pos;
			if (*nwords == cap) {
				cap *= 2;
				cmake_word *nw = (cmake_word *)realloc(w, cap * sizeof(cmake_word));
				if (!nw) { free(w); return -1; }
				w = nw;
			}
			w[*nwords].start = wstart;
			w[*nwords].end = wend;
			w[*nwords].quoted = 1;
			(*nwords)++;
			continue;
		}

		/* start of an unquoted word */
		size_t wstart = pos;
		while (pos < arg_end && data[pos] != ' ' && data[pos] != '\t' && data[pos] != '\r' && data[pos] != '\n') pos++;
		size_t wend = pos;
		if (*nwords == cap) {
			cap *= 2;
			cmake_word *nw = (cmake_word *)realloc(w, cap * sizeof(cmake_word));
			if (!nw) { free(w); return -1; }
			w = nw;
		}
		w[*nwords].start = wstart;
		w[*nwords].end = wend;
		w[*nwords].quoted = 0;
		(*nwords)++;
	}

	*words = w;
	return 0;
}

static int is_keyword_word(const unsigned char *data, const cmake_word *w)
{
	if (w->quoted) return 0;
	if (w->start == w->end) return 0;
	if (!((data[w->start] >= 'A' && data[w->start] <= 'Z'))) return 0;
	for (size_t i = w->start; i < w->end; i++) {
		unsigned char c = data[i];
		if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return 0;
	}
	return 1;
}

static int word_is_keyword_name(const unsigned char *data, const cmake_word *w, const char *name)
{
	if (!is_keyword_word(data, w)) return 0;
	size_t len = strlen(name);
	if (w->end - w->start != len) return 0;
	return memcmp(data + w->start, name, len) == 0;
}

static int cmd_add(const char *root, const char *lib, const char *folder)
{
	/* 1. Validate: name must match [a-z0-9_]+, must not be "janus", lib must exist */
	size_t len = strlen(lib);
	if (len == 0) {
		fprintf(stderr, "janus: library name is empty\n");
		return 1;
	}
	for (size_t i = 0; i < len; i++) {
		unsigned char c = (unsigned char)lib[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
			fprintf(stderr, "janus: invalid library name %s\n", lib);
			return 1;
		}
	}
	if (strcmp(lib, "janus") == 0) {
		fprintf(stderr, "janus: libjanus is always linked\n");
		return 1;
	}

	/* <root>/sh2eb-elf/lib/lib<name>.a must exist */
	char *libpath = str_join(root, "sh2eb-elf/lib/lib");
	if (!libpath) return 1;
	{
		size_t lp = strlen(libpath);
		char *tmp = (char *)realloc(libpath, lp + len + 2 + 1);
		if (!tmp) { free(libpath); return 1; }
		libpath = tmp;
		memcpy(libpath + lp, lib, len);
		libpath[lp + len] = '.';
		libpath[lp + len + 1] = 'a';
		libpath[lp + len + 2] = '\0';
	}
	if (!path_exists(libpath)) {
		fprintf(stderr, "janus: library %s not found\n", lib);
		free(libpath);
		return 1;
	}
	free(libpath);

	/* 2. Read CMakeLists.txt */
	char *cmake_path = str_join(folder, "CMakeLists.txt");
	if (!cmake_path) return 1;
	size_t fsize;
	unsigned char *data = read_file(cmake_path, &fsize);
	if (!data) {
		fprintf(stderr, "janus: cannot read %s\n", cmake_path);
		free(cmake_path);
		return 1;
	}

	/* 3. Find the first saturn_add_disc( ... ) */
	int found_call = 0;
	size_t open_paren = 0;
	size_t close_paren = 0;

	for (size_t i = 0; i + 15 <= fsize; i++) {
		if (memcmp(data + i, "saturn_add_disc", 15) != 0) continue;
		if (i > 0) {
			unsigned char prev = data[i - 1];
			if ((prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') ||
			    (prev >= '0' && prev <= '9') || prev == '_') continue;
		}
		size_t j = i + 15;
		while (j < fsize && (data[j] == ' ' || data[j] == '\t' || data[j] == '\n' || data[j] == '\r')) j++;
		if (j >= fsize || data[j] != '(') continue;
		int depth = 1;
		int in_quote = 0;
		size_t k = j + 1;
		while (k < fsize && depth > 0) {
			if (in_quote) {
				if (data[k] == '\\') {
					k++;
				} else if (data[k] == '"') {
					in_quote = 0;
				}
			} else {
				if (data[k] == '"') in_quote = 1;
				else if (data[k] == '(') depth++;
				else if (data[k] == ')') {
					depth--;
					if (depth == 0) close_paren = k;
				}
			}
			k++;
		}
		if (depth == 0) {
			found_call = 1;
			open_paren = j;
			break;
		}
	}

	if (!found_call) {
		fprintf(stderr, "janus: no saturn_add_disc call found\n");
		free(data);
		free(cmake_path);
		return 1;
	}

	/* 4. Tokenize the arguments */
	size_t arg_start = open_paren + 1;
	size_t arg_end = close_paren;

	cmake_word *words = NULL;
	size_t nwords = 0;
	if (tokenize_cmake_args(data, arg_start, arg_end, &words, &nwords) != 0) {
		fprintf(stderr, "janus: memory error\n");
		free(data);
		free(cmake_path);
		return 1;
	}

	/* 5. Find LIBRARIES and SOURCES keywords and their lists */
	int has_libraries = 0;
	int lib_already_there = 0;
	int has_sources = 0;
	size_t lib_kw_idx = 0;
	size_t src_kw_idx = 0;
	size_t src_last_word_idx = 0;

	for (size_t i = 0; i < nwords; i++) {
		if (!is_keyword_word(data, &words[i])) continue;
		if (word_is_keyword_name(data, &words[i], "LIBRARIES")) {
			has_libraries = 1;
			lib_kw_idx = i;
			/* Check subsequent words until next keyword for the lib name */
			for (size_t j = i + 1; j < nwords; j++) {
				if (is_keyword_word(data, &words[j])) break;
				if (!words[j].quoted &&
				    words[j].end - words[j].start == len &&
				    memcmp(data + words[j].start, lib, len) == 0) {
					lib_already_there = 1;
					break;
				}
			}
		} else if (word_is_keyword_name(data, &words[i], "SOURCES")) {
			has_sources = 1;
			src_kw_idx = i;
			/* Find the last word in the SOURCES list */
			src_last_word_idx = i;
			for (size_t j = i + 1; j < nwords; j++) {
				if (is_keyword_word(data, &words[j])) break;
				src_last_word_idx = j;
			}
		}
	}

	/* 6. Already listed: print and exit 0, write nothing */
	if (has_libraries && lib_already_there) {
		printf("%s is already in %s\n", lib, cmake_path);
		free(words);
		free(data);
		free(cmake_path);
		return 0;
	}

	/* 7. With no SOURCES keyword, refuse */
	if (!has_sources) {
		fprintf(stderr, "janus: no SOURCES keyword in saturn_add_disc\n");
		free(words);
		free(data);
		free(cmake_path);
		return 1;
	}

	/* 8. Build the new file content */
	size_t insert_pos = 0;
	size_t insert_len = 0;
	unsigned char *insert_buf = NULL;

	if (has_libraries) {
		/* Insert " <name>" right after the last word of the LIBRARIES list */
		size_t last_lib_word_idx = lib_kw_idx;
		for (size_t j = lib_kw_idx + 1; j < nwords; j++) {
			if (is_keyword_word(data, &words[j])) break;
			last_lib_word_idx = j;
		}

		insert_pos = words[last_lib_word_idx].end;

		insert_len = 1 + len;
		insert_buf = (unsigned char *)malloc(insert_len);
		if (!insert_buf) {
			fprintf(stderr, "janus: memory error\n");
			free(words);
			free(data);
			free(cmake_path);
			return 1;
		}
		insert_buf[0] = ' ';
		memcpy(insert_buf + 1, lib, len);
	} else {
		/* Insert a new line or append to the line of the closing paren */
		size_t last_src_word_end = words[src_last_word_idx].end;

		int same_line_as_close = 0;
		{
			size_t p = last_src_word_end;
			while (p < close_paren) {
				if (data[p] == '\n') break;
				p++;
			}
			if (p >= close_paren) same_line_as_close = 1;
		}

		if (same_line_as_close) {
			/* Insert " LIBRARIES <name>" right before the closing ) */
			insert_pos = close_paren;
			insert_len = 1 + 10 + len;
			insert_buf = (unsigned char *)malloc(insert_len);
			if (!insert_buf) {
				fprintf(stderr, "janus: memory error\n");
				free(words);
				free(data);
				free(cmake_path);
				return 1;
			}
			memcpy(insert_buf, " LIBRARIES ", 11);
			memcpy(insert_buf + 11, lib, len);
		} else {
			/* Find the end of the line holding the last word of SOURCES */
			size_t nl = last_src_word_end;
			while (nl < fsize && data[nl] != '\n') nl++;
			int is_crlf = (nl < fsize && nl > 0 && data[nl - 1] == '\r');
			size_t after_line = (nl < fsize) ? nl + 1 : fsize;

			/* indent: run of spaces/tabs from line start to the SOURCES keyword */
			size_t line_start = words[src_kw_idx].start;
			while (line_start > 0 && data[line_start - 1] != '\n') line_start--;
			size_t indent_len = 0;
			while (line_start + indent_len < words[src_kw_idx].start &&
			       (data[line_start + indent_len] == ' ' || data[line_start + indent_len] == '\t'))
				indent_len++;

			insert_pos = after_line;
			insert_len = indent_len + 10 + len + (is_crlf ? 2 : 1);
			insert_buf = (unsigned char *)malloc(insert_len);
			if (!insert_buf) {
				fprintf(stderr, "janus: memory error\n");
				free(words);
				free(data);
				free(cmake_path);
				return 1;
			}
			memcpy(insert_buf, data + line_start, indent_len);
			memcpy(insert_buf + indent_len, "LIBRARIES ", 10);
			memcpy(insert_buf + indent_len + 10, lib, len);
			size_t off = indent_len + 10 + len;
			if (is_crlf) {
				insert_buf[off] = '\r';
				insert_buf[off + 1] = '\n';
			} else {
				insert_buf[off] = '\n';
			}
		}
	}

	/* 9. Write back in binary */
	size_t new_size = fsize + insert_len;
	unsigned char *new_data = (unsigned char *)malloc(new_size);
	if (!new_data) {
		fprintf(stderr, "janus: memory error\n");
		free(insert_buf);
		free(words);
		free(data);
		free(cmake_path);
		return 1;
	}
	memcpy(new_data, data, insert_pos);
	memcpy(new_data + insert_pos, insert_buf, insert_len);
	memcpy(new_data + insert_pos + insert_len, data + insert_pos, fsize - insert_pos);

	FILE *f = open_wb(cmake_path);
	if (!f) {
		fprintf(stderr, "janus: cannot write %s\n", cmake_path);
		free(new_data);
		free(insert_buf);
		free(words);
		free(data);
		free(cmake_path);
		return 1;
	}
	int write_ok = 1;
	if (new_size > 0 && fwrite(new_data, 1, new_size, f) != new_size) write_ok = 0;
	if (fclose(f) != 0) write_ok = 0;
	if (!write_ok) {
		fprintf(stderr, "janus: write error %s\n", cmake_path);
		free(new_data);
		free(insert_buf);
		free(words);
		free(data);
		free(cmake_path);
		return 1;
	}

	printf("Added %s to %s\n", lib, cmake_path);
	free(new_data);
	free(insert_buf);
	free(words);
	free(data);
	free(cmake_path);
	return 0;
}

/* ---- janus framecheck and janus check: the frame check (#658) ---- */

static void print_usage(FILE *f);

/* What janus check reads and writes in a project, beside its CMakeLists.txt. check/ is the project's (it goes in
   its repository); build/check/ is what a run leaves, under build/ that the template's .gitignore keeps out. */
#define CHECK_EXPECTED "check/expected.json"
#define CHECK_DISC_DIR "build/saturn"
#define CHECK_OUT_DIR "build/check"
#define CHECK_FRAME "build/check/frame.png"
#define CHECK_DIFF "build/check/diff.png"
/* The settings' file name: sdk/tests' emulator.ini, the same sections and keys, so one file serves both. */
#define CHECK_INI_NAME "emulator.ini"
#define CHECK_INI_ENV "JANUS_EMULATOR_INI"
/* framecheck.py's BIOS_FILES: the file names of the three regions' dumps in [bios] dir. */
static const char *const check_bios_names[][2] = {
	{ "us", "Bios Saturn 1.01a (U) [!].bin" },
	{ "eur", "Sega Saturn BIOS (EUR).bin" },
	{ "jp", "Bios Saturn 1.00 (J) [!].bin" },
};
#define CHECK_BIOS_DEFAULT "us"
#ifdef _WIN32
#define CHECK_HEADLESS_NAME "chevoz_headless.exe"
#define CHECK_WINDOW_NAME "chevoz.exe"
#else
#define CHECK_HEADLESS_NAME "chevoz_headless"
#define CHECK_WINDOW_NAME "chevoz"
#endif

static void print_lines(const fc_lines *l)
{
	for (size_t i = 0; i < l->n; i++)
		printf("%s\n", l->lines[i]);
}

/* Writes where the frame differs, from the marks fc_check left. 0, or -1. */
static int write_diff(const char *path, int w, int h, const unsigned char *rgba, const unsigned char *marks,
	size_t *count)
{
	size_t n = 0;
	for (size_t i = 0; i < (size_t)w * (size_t)h; i++)
		n += marks[i] ? 1 : 0;
	*count = n;
	unsigned char *pic = (unsigned char *)malloc((size_t)w * (size_t)h * 4);
	if (!pic) return -1;
	fc_diff_picture(w, h, rgba, marks, pic);
	int rc = fc_write_png(path, w, h, pic);
	free(pic);
	return rc;
}

/* What a frame that fails leaves for whoever reads the run and not the console (#690), in a folder that is there:
   expected.png, obtained.png, diff.png, and report.json, how many pixels differ and the first and last column and row
   they are in. A frame of another size than its reference has no pixels to compare: pixels is -1, the expected picture
   the reference and the diff the frame. 0, or -1. */
static int write_report(const char *folder, const fc_expected *e, int w, int h, const unsigned char *rgba,
	const unsigned char *marks)
{
	int other_size = e->ref_rgba != NULL && (e->rw != w || e->rh != h);
	int x0 = w, y0 = h, x1 = -1, y1 = -1, rc = -1;
	long count = 0;
	char *expected = str_join(folder, "expected.png"), *obtained = str_join(folder, "obtained.png");
	char *diff = str_join(folder, "diff.png"), *json = str_join(folder, "report.json");
	unsigned char *pic = (unsigned char *)malloc((size_t)w * (size_t)h * 4);
	FILE *f = NULL;
	if (!expected || !obtained || !diff || !json || !pic) goto out;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (!marks[(size_t)y * (size_t)w + (size_t)x]) continue;
			count++;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			if (y > y1) y1 = y;
		}
	}
	if (other_size) {
		if (fc_write_png(expected, e->rw, e->rh, e->ref_rgba) != 0) goto out;
	} else {
		fc_expected_picture(e, w, h, rgba, marks, pic);
		if (fc_write_png(expected, w, h, pic) != 0) goto out;
	}
	fc_diff_picture(w, h, rgba, other_size ? NULL : marks, pic);
	if (fc_write_png(obtained, w, h, rgba) != 0 || fc_write_png(diff, w, h, pic) != 0) goto out;
	f = open_wb(json);
	if (!f) goto out;
	fprintf(f, "{\"width\": %d, \"height\": %d, \"pixels\": %ld", w, h, other_size ? -1L : count);
	if (!other_size && count > 0) fprintf(f, ", \"box\": [%d, %d, %d, %d]", x0, y0, x1, y1);
	fprintf(f, "}\n");
	rc = ferror(f) ? -1 : 0;
	if (fclose(f) != 0) rc = -1;
out:
	free(expected); free(obtained); free(diff); free(json); free(pic);
	return rc;
}

/* janus framecheck <expected.json> [<frame.png> [--diff <out.png>] [--report <folder>]]: the check
   sdk/tests/framecheck.py runs.
   With no frame it reads expected.json and prints its count of frames; with one it checks it and prints every
   line. Exit 0 everything matches, 1 not, 2 expected.json or the frame cannot be read (its reason on stderr,
   "framecheck: " in front, as framecheck.py printed it). */
static int cmd_framecheck(int argc, char **argv)
{
	const char *expected = NULL, *frame = NULL, *diff = NULL, *folder = NULL;
	for (int i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--diff") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: --diff requires a file\n"); return 2; }
			diff = argv[++i];
		} else if (strcmp(argv[i], "--report") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: --report requires a folder\n"); return 2; }
			folder = argv[++i];
		} else if (argv[i][0] == '-' && argv[i][1] != '\0') {
			fprintf(stderr, "janus: unknown option %s\n", argv[i]);
			return 2;
		} else if (!expected) {
			expected = argv[i];
		} else if (!frame) {
			frame = argv[i];
		} else {
			fprintf(stderr, "janus: too many arguments\n");
			return 2;
		}
	}
	if (!expected) {
		print_usage(stderr);
		return 2;
	}
	if ((diff || folder) && !frame) {
		fprintf(stderr, "janus: %s needs a frame\n", diff ? "--diff" : "--report");
		return 2;
	}

	char err[1024];
	fc_expected e;
	if (fc_load_expected(expected, &e, err, sizeof(err)) != 0) {
		fprintf(stderr, "framecheck: %s\n", err);
		return 2;
	}
	if (!frame) {
		printf("frames %ld\n", e.frames);
		fc_free_expected(&e);
		return 0;
	}

	int w, h, rc = 2;
	unsigned char *rgba = NULL, *marks = NULL;
	fc_lines lines = { 0 };
	if (fc_read_png(frame, &w, &h, &rgba, err, sizeof(err)) != 0) {
		fprintf(stderr, "framecheck: %s\n", err);
		goto out;
	}
	marks = (unsigned char *)calloc((size_t)w * (size_t)h, 1);
	if (!marks) { fprintf(stderr, "framecheck: out of memory\n"); goto out; }
	int ok = fc_check(&e, w, h, rgba, &lines, marks);
	if (ok < 0) { fprintf(stderr, "framecheck: out of memory\n"); goto out; }
	print_lines(&lines);
	rc = ok ? 0 : 1;
	if (!ok && diff) {
		size_t count;
		if (write_diff(diff, w, h, rgba, marks, &count) != 0) {
			fprintf(stderr, "framecheck: cannot write %s\n", diff);
			rc = 2;
		}
	}
	if (!ok && folder && write_report(folder, &e, w, h, rgba, marks) != 0) {
		fprintf(stderr, "framecheck: cannot write the report in %s\n", folder);
		rc = 2;
	}
out:
	fc_free_lines(&lines);
	free(marks);
	stbi_image_free(rgba);
	fc_free_expected(&e);
	return rc;
}

/* ---- the settings: an emulator.ini ---- */

typedef struct {
	char *dir;       /* the file's folder: relative paths in it are from there */
	char *native;    /* [emulator] native */
	char *window;    /* [emulator] window: chevoz, the emulator with a window */
	char *bios;      /* [bios] default: us, eur, jp or a file */
	char *bios_dir;  /* [bios] dir */
	char *firmware;  /* [cdblock] firmware */
} check_ini;

static void free_ini(check_ini *ini)
{
	free(ini->dir); free(ini->native); free(ini->window); free(ini->bios); free(ini->bios_dir); free(ini->firmware);
	memset(ini, 0, sizeof(*ini));
}

/* configparser's keys are case-insensitive (its optionxform lowers them); its sections are not. */
static void lower_ascii(char *s)
{
	for (; *s; s++) *s = (char)tolower((unsigned char)*s);
}

static char *trim(char *s)
{
	while (*s == ' ' || *s == '\t') s++;
	size_t n = strlen(s);
	while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
	return s;
}

/* Reads the keys janus check uses, as Python's configparser reads them for framecheck.py: [section], key = value,
   lines that start with # or ; are comments, an empty value is no value. 0, or -1 when the file cannot be read. */
static int read_ini(const char *path, check_ini *ini)
{
	size_t size;
	unsigned char *data = read_file(path, &size);
	if (!data) return -1;
	char section[64] = "";
	char *line = (char *)data;
	while (line && *line) {
		char *next = strchr(line, '\n');
		if (next) *next++ = '\0';
		char *t = trim(line);
		if (*t == '[') {
			char *end = strchr(t, ']');
			if (end) {
				*end = '\0';
				snprintf(section, sizeof(section), "%s", trim(t + 1));
			}
		} else if (*t != '#' && *t != ';' && *t != '\0') {
			char *eq = strchr(t, '=');
			if (eq) {
				*eq = '\0';
				char *key = trim(t), *value = trim(eq + 1);
				lower_ascii(key);
				char **slot = NULL;
				if (strcmp(section, "emulator") == 0 && strcmp(key, "native") == 0) slot = &ini->native;
				else if (strcmp(section, "emulator") == 0 && strcmp(key, "window") == 0) slot = &ini->window;
				else if (strcmp(section, "bios") == 0 && strcmp(key, "default") == 0) slot = &ini->bios;
				else if (strcmp(section, "bios") == 0 && strcmp(key, "dir") == 0) slot = &ini->bios_dir;
				else if (strcmp(section, "cdblock") == 0 && strcmp(key, "firmware") == 0) slot = &ini->firmware;
				if (slot && *value) {
					free(*slot);
					*slot = str_dup(value);
				}
			}
		}
		line = next;
	}
	free(data);
	char *dir = str_dup(path);
	if (!dir) return -1;
	char *s = strrchr(dir, '/');
	char *b = strrchr(dir, '\\');
	if (b && (!s || b > s)) s = b;
	if (s) *s = '\0'; else { free(dir); dir = str_dup("."); }
	ini->dir = dir;
	return 0;
}

static int is_absolute(const char *p)
{
	if (p[0] == '/' || p[0] == '\\') return 1;
	return isalpha((unsigned char)p[0]) && p[1] == ':';
}

/* A path from the settings: relative ones are from the file's folder (sdk/tests' are from the repository's root,
   which an outside project doesn't have). */
static char *ini_path(const check_ini *ini, const char *value)
{
	return is_absolute(value) ? str_dup(value) : str_join(ini->dir, value);
}

/* ---- running the headless ---- */

/* How a child ended. A crash is not "did not start": on Windows a crashed process's exit code is the NTSTATUS that
   stopped it (0xC0000005, an access violation), which as an int is negative and used to read as a process never
   created (#888); on POSIX it is a signal. */
typedef struct {
	int started;		/* 0: the process was never created (or exec failed) */
	int crashed;		/* 1: it was stopped, not exited: code is the NTSTATUS (Windows) or the signal (POSIX) */
	unsigned long code;	/* its exit code when it exited */
} child_end;

/* NTSTATUS's severity is its top two bits, and an error's are both set; 0xC in the top nibble with the customer bit
   (0x2) clear is a system error status, the codes Windows ends a crashed process with (0xC0000005 access
   violation, 0xC00000FD stack overflow, 0xC0000409 fast fail). exit(-1)'s 0xFFFFFFFF is not one: it is an exit. */
#define NTSTATUS_ERROR_NIBBLE 0xCul
#define NTSTATUS_NIBBLE_SHIFT 28

/* "0xC0000005" or "signal 11": what stopped a crashed child. */
static void crash_text(const child_end *e, char *buf, size_t size)
{
#ifdef _WIN32
	snprintf(buf, size, "0x%08lX", e->code);
#else
	snprintf(buf, size, "signal %lu", e->code);
#endif
}

#ifdef _WIN32
/* The end of a process that ran: an exit, or a crash when its code is a system error NTSTATUS. */
static void windows_end(DWORD code, child_end *end)
{
	end->started = 1;
	end->code = (unsigned long)code;
	end->crashed = ((unsigned long)code >> NTSTATUS_NIBBLE_SHIFT) == NTSTATUS_ERROR_NIBBLE;
}

/* One argument quoted for CommandLineToArgvW and the CRT, which is how the headless reads its command line:
   backslashes before a quote doubled, quotes escaped, the whole in quotes. */
static void append_quoted(wchar_t *out, size_t *pos, const wchar_t *arg)
{
	out[(*pos)++] = L'"';
	for (const wchar_t *p = arg;; p++) {
		size_t slashes = 0;
		while (*p == L'\\') { slashes++; p++; }
		if (*p == L'\0') {
			for (size_t i = 0; i < slashes * 2; i++) out[(*pos)++] = L'\\';
			break;
		}
		if (*p == L'"') {
			for (size_t i = 0; i < slashes * 2 + 1; i++) out[(*pos)++] = L'\\';
		} else {
			for (size_t i = 0; i < slashes; i++) out[(*pos)++] = L'\\';
		}
		out[(*pos)++] = *p;
	}
	out[(*pos)++] = L'"';
}

/* Runs argv[0] with argv, its output on ours; its exit code, or -1 when it did not start or crashed (end says
   which). */
static int run_process(char *const *argv, child_end *end)
{
	size_t cap = 1, n = 0;
	wchar_t **w = NULL;
	memset(end, 0, sizeof(*end));
	for (n = 0; argv[n]; n++) {}
	w = (wchar_t **)calloc(n, sizeof(*w));
	if (!w) return -1;
	for (size_t i = 0; i < n; i++) {
		if (utf8_to_wide(argv[i], &w[i]) != 0) { cap = 0; break; }
		cap += wcslen(w[i]) * 2 + 3;
	}
	int rc = -1;
	wchar_t *cmd = cap ? (wchar_t *)malloc(cap * sizeof(wchar_t)) : NULL;
	if (cmd) {
		size_t pos = 0;
		for (size_t i = 0; i < n; i++) {
			if (i) cmd[pos++] = L' ';
			append_quoted(cmd, &pos, w[i]);
		}
		cmd[pos] = L'\0';
		STARTUPINFOW si;
		PROCESS_INFORMATION pi;
		memset(&si, 0, sizeof(si));
		si.cb = sizeof(si);
		if (CreateProcessW(w[0], cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
			DWORD code = 1;
			WaitForSingleObject(pi.hProcess, INFINITE);
			GetExitCodeProcess(pi.hProcess, &code);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			windows_end(code, end);
			rc = end->crashed ? -1 : (int)code;
		}
		free(cmd);
	}
	for (size_t i = 0; i < n; i++) free(w[i]);
	free(w);
	return rc;
}

static void remove_file(const char *path)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return;
	_wremove(w);
	free(w);
}

/* The file's last write time, in the platform's units: only compared with another of the same call. */
static int file_mtime(const char *path, unsigned long long *t)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(path, &w) != 0) return -1;
	WIN32_FILE_ATTRIBUTE_DATA a;
	BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a);
	free(w);
	if (!ok) return -1;
	*t = ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
	return 0;
}
#else
static void remove_file(const char *path)
{
	remove(path);
}

static int run_process(char *const *argv, child_end *end)
{
	pid_t pid;
	memset(end, 0, sizeof(*end));
	if (posix_spawn(&pid, argv[0], NULL, NULL, argv, environ) != 0) return -1;
	end->started = 1;
	int status;
	if (waitpid(pid, &status, 0) < 0) return -1;
	if (WIFSIGNALED(status)) {
		end->crashed = 1;
		end->code = (unsigned long)WTERMSIG(status);
		return -1;
	}
	end->code = WIFEXITED(status) ? (unsigned long)WEXITSTATUS(status) : 0;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int file_mtime(const char *path, unsigned long long *t)
{
	struct stat st;
	if (stat(path, &st) != 0) return -1;
#ifdef __APPLE__
	*t = (unsigned long long)st.st_mtimespec.tv_sec * 1000000000ull + (unsigned long long)st.st_mtimespec.tv_nsec;
#else
	*t = (unsigned long long)st.st_mtim.tv_sec * 1000000000ull + (unsigned long long)st.st_mtim.tv_nsec;
#endif
	return 0;
}
#endif

/* ---- janus check ---- */

typedef struct {
	char *cue;
	int count;
} cue_ctx;

static int cue_cb(const char *name, int is_dir, void *user)
{
	cue_ctx *c = (cue_ctx *)user;
	size_t n = strlen(name);
	if (!is_dir && n > 4 && strcmp(name + n - 4, ".cue") == 0) {
		c->count++;
		if (!c->cue) c->cue = str_dup(name);
	}
	return 0;
}

/* The settings file: --config, then JANUS_EMULATOR_INI, then the project's emulator.ini, then the install's
   share/janus/emulator.ini. NULL when there is none. */
static char *find_ini(const char *root, const char *project, const char *config)
{
	if (config) return str_dup(config);
	const char *env = getenv(CHECK_INI_ENV);
	if (env && *env) return str_dup(env);
	char *p = str_join(project, CHECK_INI_NAME);
	if (p && path_exists(p)) return p;
	free(p);
	p = str_join(root, "share/janus/" CHECK_INI_NAME);
	if (p && path_exists(p)) return p;
	free(p);
	return NULL;
}

/* Where the headless, the BIOS and the CD block's firmware are: what janus check and janus run hand the headless. */
typedef struct {
	char *ini_file;	/* the emulator.ini read, NULL when there was none */
	char *headless;
	char *window;	/* chevoz: looked for only by janus run --window */
	char *bios;
	char *firmware;	/* NULL: the headless's own CD block */
} emu_paths;

static void free_emu_paths(emu_paths *p)
{
	free(p->ini_file); free(p->headless); free(p->window); free(p->bios); free(p->firmware);
	memset(p, 0, sizeof(*p));
}

/* Fills out from the emulator.ini find_ini finds, or the install's bin/ for the emulator. window: janus run --window,
   which runs chevoz and needs no headless (#771); every other caller runs the headless. 0, or -1 with the reason on
   stderr. */
static int resolve_emulator(const char *root, const char *project, const char *config, int window, emu_paths *out)
{
	int rc = -1;
	check_ini ini;
	memset(&ini, 0, sizeof(ini));
	memset(out, 0, sizeof(*out));
	out->ini_file = find_ini(root, project, config);
	if (out->ini_file && read_ini(out->ini_file, &ini) != 0) {
		fprintf(stderr, "janus: cannot read %s\n", out->ini_file);
		goto out;
	}
	if (ini.native) {
		out->headless = ini_path(&ini, ini.native);
	} else {
		/* The SDK's package puts the headless beside janus, in the install's bin/ (#657, tools/package/package.py);
		   an install made from the repository has none there, and names a build's in [emulator] native. */
		out->headless = str_join(root, "bin/" CHECK_HEADLESS_NAME);
	}
	/* chevoz, the emulator with a window, is beside the headless in the package's bin/ (#739); a build of emu/ names
	   its own in [emulator] window. Only janus run --window needs it, and says when it isn't there. */
	out->window = ini.window ? ini_path(&ini, ini.window) : str_join(root, "bin/" CHECK_WINDOW_NAME);
	if (!window && (!out->headless || !path_exists(out->headless))) {
		fprintf(stderr, "janus: no headless at %s: set [emulator] native in an %s (--config, %s, the project's or "
			"the install's share/janus/)\n", out->headless ? out->headless : "?", CHECK_INI_NAME, CHECK_INI_ENV);
		goto out;
	}
	const char *bios_choice = ini.bios ? ini.bios : CHECK_BIOS_DEFAULT;
	for (size_t i = 0; i < sizeof(check_bios_names) / sizeof(check_bios_names[0]); i++) {
		if (strcmp(bios_choice, check_bios_names[i][0]) == 0) {
			if (!ini.bios_dir) {
				fprintf(stderr, "janus: BIOS %s: no [bios] dir in %s\n", bios_choice,
					out->ini_file ? out->ini_file : "an " CHECK_INI_NAME);
				goto out;
			}
			char *d = ini_path(&ini, ini.bios_dir);
			out->bios = d ? str_join(d, check_bios_names[i][1]) : NULL;
			free(d);
			break;
		}
	}
	if (!out->bios && ini.bios) out->bios = ini_path(&ini, ini.bios);
	if (!out->bios || !path_exists(out->bios)) {
		fprintf(stderr, "janus: %s: no such BIOS\n", out->bios ? out->bios : bios_choice);
		goto out;
	}
	if (ini.firmware && strcmp(ini.firmware, "none") != 0) out->firmware = ini_path(&ini, ini.firmware);
	rc = 0;
out:
	free_ini(&ini);
	if (rc != 0) free_emu_paths(out);
	return rc;
}

/* The disc: the one .cue in the project's disc_dir, or NULL with the reason on stderr. */
static char *find_disc(const char *project, const char *disc_dir_rel, const char *build_hint)
{
	char *cue = NULL;
	char *disc_dir = str_join(project, disc_dir_rel);
	cue_ctx cc = { NULL, 0 };
	if (disc_dir && path_is_dir(disc_dir)) list_dir(disc_dir, cue_cb, &cc);
	if (cc.count == 1) cue = str_join(disc_dir, cc.cue);
	else if (cc.count == 0) fprintf(stderr, "janus: no disc in %s: build the project first (%s)\n", disc_dir ? disc_dir : disc_dir_rel, build_hint);
	else fprintf(stderr, "janus: %d discs in %s: say which with --disc\n", cc.count, disc_dir);
	free(cc.cue);
	free(disc_dir);
	return cue;
}

/* The "png" of expected.json when it is a plain file name, which --accept writes beside expected.json in check/:
   NULL when it is anything else (a folder in it, "..", an absolute path), so a project's expected.json cannot make
   --accept write outside its check/ folder. */
static char *accept_png_name(const char *expected)
{
	size_t size;
	unsigned char *data = read_file(expected, &size);
	if (!data) return NULL;
	cJSON *root = cJSON_Parse((const char *)data);
	free(data);
	char *name = NULL;
	const cJSON *png = root ? cJSON_GetObjectItemCaseSensitive(root, "png") : NULL;
	if (png && cJSON_IsString(png)) {
		const char *v = png->valuestring;
		if (*v && strcmp(v, ".") != 0 && strcmp(v, "..") != 0 && !strchr(v, '/') && !strchr(v, '\\') && !strchr(v, ':'))
			name = str_dup(v);
	}
	cJSON_Delete(root);
	return name;
}

static int copy_file(const char *from, const char *to)
{
	size_t size;
	unsigned char *data = read_file(from, &size);
	if (!data) return -1;
	FILE *f = open_wb(to);
	int rc = -1;
	if (f) {
		rc = (size == 0 || fwrite(data, 1, size, f) == size) ? 0 : -1;
		if (fclose(f) != 0) rc = -1;
	}
	free(data);
	return rc;
}

/* janus check [<project folder>] [--accept] [--config <ini>] [--disc <cue>]: runs the project's disc in the
   headless for expected.json's count of frames and checks the last frame. 0 PASS, 1 FAIL, 2 the check cannot run.
   With --accept, the frame the last check wrote (build/check/frame.png, which the user has looked at) becomes the
   project's expected frame. */
static int cmd_check(const char *root, int argc, char **argv)
{
	const char *project = ".", *config = NULL, *disc = NULL;
	int accept = 0, have_project = 0;
	for (int i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--accept") == 0) {
			accept = 1;
		} else if (strcmp(argv[i], "--config") == 0 || strcmp(argv[i], "--disc") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: %s requires a file\n", argv[i]); return 2; }
			if (argv[i][2] == 'c') config = argv[++i]; else disc = argv[++i];
		} else if (argv[i][0] == '-' && argv[i][1] != '\0') {
			fprintf(stderr, "janus: unknown option %s\n", argv[i]);
			return 2;
		} else if (!have_project) {
			project = argv[i];
			have_project = 1;
		} else {
			fprintf(stderr, "janus: too many arguments\n");
			return 2;
		}
	}

	int rc = 2;
	char err[1024];
	fc_expected e;
	memset(&e, 0, sizeof(e));
	emu_paths emu;
	memset(&emu, 0, sizeof(emu));
	char *expected = str_join(project, CHECK_EXPECTED);
	char *frame = str_join(project, CHECK_FRAME);
	char *diff = str_join(project, CHECK_DIFF);
	char *out_dir = str_join(project, CHECK_OUT_DIR);
	char *build_dir = str_join(project, "build");
	char *cue = NULL;
	unsigned char *rgba = NULL, *marks = NULL;
	fc_lines lines = { 0 };
	if (!expected || !frame || !diff || !out_dir || !build_dir) goto out;

	/* expected.json first, its png apart: a project's first check has no expected frame yet, and must still run to
	   write the frame --accept takes (#860). A png that is there but can't be read stops the check, as before. */
	if (fc_load_expected_json(expected, &e, err, sizeof(err)) != 0) {
		fprintf(stderr, "janus: %s\n", err);
		goto out;
	}
	int no_png_yet = e.png_path && !path_exists(e.png_path);
	if (!no_png_yet && !accept && fc_load_png(&e, err, sizeof(err)) != 0) {
		fprintf(stderr, "janus: %s\n", err);
		goto out;
	}

	/* The disc: --disc, or the one .cue the project's build wrote. */
	if (disc) {
		cue = str_dup(disc);
	} else {
		cue = find_disc(project, CHECK_DISC_DIR, "cmake --build --preset saturn");
		if (!cue) goto out;
	}
	if (!path_exists(cue)) {
		fprintf(stderr, "janus: %s: no such disc\n", cue);
		goto out;
	}

	if (accept) {
		/* The frame the user looked at, not a new run: a frame older than the disc is of another program. */
		unsigned long long tf, tc;
		if (!e.png_path) {
			fprintf(stderr, "janus: %s names no \"png\": its check is by regions, which --accept cannot write\n", expected);
			goto out;
		}
		if (file_mtime(frame, &tf) != 0) {
			fprintf(stderr, "janus: no %s: run janus check first and look at the frame it writes\n", frame);
			goto out;
		}
		if (file_mtime(cue, &tc) == 0 && tf < tc) {
			fprintf(stderr, "janus: %s is older than %s: run janus check again and look at the new frame\n", frame, cue);
			goto out;
		}
		char *name = accept_png_name(expected);
		if (!name) {
			fprintf(stderr, "janus: %s: --accept writes only a \"png\" that is a file name beside it in check/\n", expected);
			goto out;
		}
		char *rel = str_join("check", name);
		char *target = rel ? str_join(project, rel) : NULL;
		free(rel);
		free(name);
		if (!target || copy_file(frame, target) != 0) {
			fprintf(stderr, "janus: cannot write %s\n", target ? target : "check/");
			free(target);
			goto out;
		}
		printf("accepted: %s is now %s\n", frame, target);
		free(target);
		rc = 0;
		goto out;
	}

	/* Where the headless and the BIOS are. */
	if (resolve_emulator(root, project, config, 0, &emu) != 0) goto out;

	if (!path_is_dir(build_dir)) make_dir(build_dir);
	if (!path_is_dir(out_dir) && make_dir(out_dir) != 0) {
		fprintf(stderr, "janus: cannot create %s\n", out_dir);
		goto out;
	}

	/* The headless's arguments are framecheck.py's: <disc.cue> <frames> <bios> --png <file>
	   [--cdblock-firmware <file>]. An earlier frame goes first, so a run that writes none isn't judged by it. */
	char frames_text[24];
	snprintf(frames_text, sizeof(frames_text), "%ld", e.frames);
	char *args[9];
	int na = 0;
	args[na++] = emu.headless;
	args[na++] = cue;
	args[na++] = frames_text;
	args[na++] = emu.bios;
	args[na++] = "--png";
	args[na++] = frame;
	if (emu.firmware) { args[na++] = "--cdblock-firmware"; args[na++] = emu.firmware; }
	args[na] = NULL;
	remove_file(frame);
	remove_file(diff);
	fflush(stdout);
	child_end end;
	int code = run_process(args, &end);
	if (code != 0 || !path_exists(frame)) {
		if (!end.started) {
			printf("FAIL: %s did not start\n", emu.headless);
		} else if (end.crashed) {
			char why[32];
			crash_text(&end, why, sizeof(why));
			printf("FAIL: the headless stopped with %s%s\n", why, path_exists(frame) ? "" : " and wrote no frame");
		} else {
			printf("FAIL: the headless ended with %d%s\n", code, path_exists(frame) ? "" : " and wrote no frame");
		}
		rc = 1;
		goto out;
	}

	int w, h;
	if (fc_read_png(frame, &w, &h, &rgba, err, sizeof(err)) != 0) {
		fprintf(stderr, "janus: %s\n", err);
		goto out;
	}
	marks = (unsigned char *)calloc((size_t)w * (size_t)h, 1);
	if (!marks) goto out;
	int ok = fc_check(&e, w, h, rgba, &lines, marks);
	if (ok < 0) goto out;
	print_lines(&lines);
	if (no_png_yet) {
		/* The regions, if any, were checked above; the frame has nothing to be checked against until it is
		   looked at and accepted. */
		printf("FAIL: no expected frame yet: look at %s and --accept it, which writes %s\n", frame, e.png_path);
		rc = 1;
	} else if (ok) {
		printf("PASS: %s, %ld frames, against %s\n", cue, e.frames, expected);
		rc = 0;
	} else {
		size_t count = 0;
		if (write_diff(diff, w, h, rgba, marks, &count) != 0) {
			fprintf(stderr, "janus: cannot write %s\n", diff);
			goto out;
		}
		printf("FAIL: %zu pixels differ. The frame: %s; where it differs (magenta): %s\n", count, frame, diff);
		printf("      If the new frame is right, janus check --accept makes it the expected one.\n");
		rc = 1;
	}

out:
	fc_free_lines(&lines);
	free(marks);
	stbi_image_free(rgba);
	fc_free_expected(&e);
	free_emu_paths(&emu);
	free(expected); free(frame); free(diff); free(out_dir); free(build_dir);
	free(cue);
	return rc;
}

/* ---- janus run (#45) ---- */

/* What janus run writes in a project when no --png says where: under build/, which the template's .gitignore keeps
   out. */
#define RUN_OUT_DIR "build/run"
#define RUN_FRAME "build/run/frame.png"
/* The frames a plain run lasts when no --frames says: the template's check/expected.json's, the frame its program
   has drawn by (it leaves the BIOS at frame 680, CMakeLists.txt.in, #658). */
#define RUN_FRAMES_DEFAULT "1200"
/* A preset's build folder, as the template's CMakePresets.json names it: build/${presetName}. */
#define RUN_BUILD_DIR "build"
#define RUN_PRESET_DEFAULT "saturn"

#ifdef _WIN32
/* Runs argv[0] with argv attached to janus's own standard input, output and error, so a client that speaks to janus
   over pipes (gdb's debug adapter reading "GDB: listening", an MCP client on stdin and stdout) speaks to the headless.
   The headless is in a job that closes with janus, so a debug adapter that ends janus ends the headless too: on
   POSIX, exec does the same by being the headless. Its exit code, or -1 when it did not start or crashed (end says
   which). */
static int run_attached(char *const *argv, child_end *end)
{
	size_t cap = 1, n = 0;
	wchar_t **w = NULL;
	memset(end, 0, sizeof(*end));
	for (n = 0; argv[n]; n++) {}
	w = (wchar_t **)calloc(n, sizeof(*w));
	if (!w) return -1;
	for (size_t i = 0; i < n; i++) {
		if (utf8_to_wide(argv[i], &w[i]) != 0) { cap = 0; break; }
		cap += wcslen(w[i]) * 2 + 3;
	}
	int rc = -1;
	wchar_t *cmd = cap ? (wchar_t *)malloc(cap * sizeof(wchar_t)) : NULL;
	HANDLE job = CreateJobObjectW(NULL, NULL);
	if (cmd && job) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
		memset(&limits, 0, sizeof(limits));
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
		size_t pos = 0;
		for (size_t i = 0; i < n; i++) {
			if (i) cmd[pos++] = L' ';
			append_quoted(cmd, &pos, w[i]);
		}
		cmd[pos] = L'\0';
		STARTUPINFOW si;
		PROCESS_INFORMATION pi;
		memset(&si, 0, sizeof(si));
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
		si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
		HANDLE std[3] = { si.hStdInput, si.hStdOutput, si.hStdError };
		for (int i = 0; i < 3; i++)
			if (std[i] && std[i] != INVALID_HANDLE_VALUE) SetHandleInformation(std[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
		if (CreateProcessW(w[0], cmd, NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
			DWORD code = 1;
			AssignProcessToJobObject(job, pi.hProcess);
			ResumeThread(pi.hThread);
			WaitForSingleObject(pi.hProcess, INFINITE);
			GetExitCodeProcess(pi.hProcess, &code);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			windows_end(code, end);
			rc = end->crashed ? -1 : (int)code;
		}
	}
	if (job) CloseHandle(job);
	free(cmd);
	for (size_t i = 0; i < n; i++) free(w[i]);
	free(w);
	return rc;
}
#else
static int run_attached(char *const *argv, child_end *end)
{
	memset(end, 0, sizeof(*end));
	fflush(stdout);
	fflush(stderr);
	execv(argv[0], argv);
	return -1;
}
#endif

/* janus run [<project folder>] [--config <ini>] [--preset <name>] [--disc <disc>] [--frames <n>] [--png <file>]
   [--input <file.json>] |
   [--gdb <port>] | [--mcp]: the headless with the emulator.ini's BIOS. The disc: --disc, or the one .cue in the
   preset's build folder (saturn by default; VS Code's launch.json asks for saturn-debug). Plain: the disc for n frames, its last frame written to the png;
   --input: the pad's buttons by frame, the headless's own file, [{"frame": n, "set": {"peripheral1": "pad", "pad1a": v}}].
   --gdb: the disc held before its first frame for gdb on 127.0.0.1:<port> (0: the system picks one; the headless says
   which on stderr, "GDB: listening on 127.0.0.1:<port>"). --mcp: the headless's MCP server on stdin and stdout, the
   machine loaded by its tools. --window: the disc in chevoz's window, with the same BIOS, until the window is closed
   (#739). */
static int cmd_run(const char *root, int argc, char **argv)
{
	const char *project = ".", *config = NULL, *disc = NULL, *frames = RUN_FRAMES_DEFAULT, *png = NULL, *gdb = NULL;
	const char *input = NULL;
	const char *preset = RUN_PRESET_DEFAULT;
	int mcp = 0, window = 0, have_project = 0, frames_given = 0;
	for (int i = 2; i < argc; i++) {
		const char *a = argv[i];
		if (strcmp(a, "--mcp") == 0) {
			mcp = 1;
		} else if (strcmp(a, "--window") == 0) {
			window = 1;
		} else if (strcmp(a, "--config") == 0 || strcmp(a, "--disc") == 0 || strcmp(a, "--frames") == 0
			|| strcmp(a, "--png") == 0 || strcmp(a, "--gdb") == 0 || strcmp(a, "--preset") == 0
			|| strcmp(a, "--input") == 0) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: %s requires a value\n", a); return 2; }
			const char *v = argv[++i];
			if (strcmp(a, "--config") == 0) config = v;
			else if (strcmp(a, "--disc") == 0) disc = v;
			else if (strcmp(a, "--frames") == 0) { frames = v; frames_given = 1; }
			else if (strcmp(a, "--png") == 0) png = v;
			else if (strcmp(a, "--preset") == 0) preset = v;
			else if (strcmp(a, "--input") == 0) input = v;
			else gdb = v;
		} else if (a[0] == '-' && a[1] != '\0') {
			fprintf(stderr, "janus: unknown option %s\n", a);
			return 2;
		} else if (!have_project) {
			project = a;
			have_project = 1;
		} else {
			fprintf(stderr, "janus: too many arguments\n");
			return 2;
		}
	}
	if ((mcp + (gdb != NULL) + window) > 1) {
		fprintf(stderr, "janus: run takes one of --gdb, --mcp and --window\n");
		return 2;
	}
	/* The window runs until it is closed and shows every frame: a count of frames and a png are the plain run's. */
	if (window && (frames_given || png)) {
		fprintf(stderr, "janus: --window takes no --frames or --png\n");
		return 2;
	}
	if (input && (window || gdb || mcp)) {
		fprintf(stderr, "janus: --input is the plain run's: not with --gdb, --mcp or --window\n");
		return 2;
	}
	for (const char *c = gdb ? gdb : "0"; *c; c++) {
		if (!isdigit((unsigned char)*c)) { fprintf(stderr, "janus: --gdb %s: not a TCP port\n", gdb); return 2; }
	}
	for (const char *c = frames; *c; c++) {
		if (!isdigit((unsigned char)*c)) { fprintf(stderr, "janus: --frames %s: not a number of frames\n", frames); return 2; }
	}

	int rc = 2;
	emu_paths emu;
	memset(&emu, 0, sizeof(emu));
	char *cue = NULL, *frame = NULL, *out_dir = NULL, *build_dir = NULL, *disc_dir = NULL, *hint = NULL;
	if (resolve_emulator(root, project, config, window, &emu) != 0) goto out;

	char *args[12];
	int na = 0;
	args[na++] = emu.headless;
	if (mcp) {
		args[na++] = "--mcp";
		args[na++] = "--bios";
		args[na++] = emu.bios;
	} else {
		if (disc) {
			cue = str_dup(disc);
		} else {
			disc_dir = str_join(RUN_BUILD_DIR, preset);
			size_t hl = sizeof("cmake --build --preset ") + strlen(preset);
			hint = (char *)malloc(hl);
			if (!disc_dir || !hint) goto out;
			snprintf(hint, hl, "cmake --build --preset %s", preset);
			cue = find_disc(project, disc_dir, hint);
		}
		if (!cue) goto out;
		if (!path_exists(cue)) {
			fprintf(stderr, "janus: %s: no such disc\n", cue);
			goto out;
		}
		if (window) {
			if (!emu.window || !path_exists(emu.window)) {
				fprintf(stderr, "janus: no chevoz at %s: set [emulator] window in an %s\n",
					emu.window ? emu.window : "?", CHECK_INI_NAME);
				goto out;
			}
			/* chevoz runs its own CD block, as the headless's --gdb does: it takes no firmware. */
			if (emu.firmware) fprintf(stderr, "janus: --window runs chevoz's own CD block, not %s\n", emu.firmware);
			args[0] = emu.window;
			args[na++] = "--bios";
			args[na++] = emu.bios;
			args[na++] = "--disc";
			args[na++] = cue;
		} else if (gdb) {
			/* The headless's --gdb runs its own CD block: it takes no firmware. */
			if (emu.firmware) fprintf(stderr, "janus: --gdb runs the headless's own CD block, not %s\n", emu.firmware);
			args[na++] = "--gdb";
			args[na++] = (char *)gdb;
			args[na++] = "--bios";
			args[na++] = emu.bios;
			args[na++] = "--disc";
			args[na++] = cue;
		} else {
			if (png) {
				frame = str_dup(png);
			} else {
				build_dir = str_join(project, "build");
				out_dir = str_join(project, RUN_OUT_DIR);
				frame = str_join(project, RUN_FRAME);
				if (!build_dir || !out_dir || !frame) goto out;
				if (!path_is_dir(build_dir)) make_dir(build_dir);
				if (!path_is_dir(out_dir) && make_dir(out_dir) != 0) {
					fprintf(stderr, "janus: cannot create %s\n", out_dir);
					goto out;
				}
			}
			if (!frame) goto out;
			args[na++] = cue;
			args[na++] = (char *)frames;
			args[na++] = emu.bios;
			args[na++] = "--png";
			args[na++] = frame;
			if (input) { args[na++] = "--input"; args[na++] = (char *)input; }
			if (emu.firmware) { args[na++] = "--cdblock-firmware"; args[na++] = emu.firmware; }
		}
	}
	args[na] = NULL;
	if (window) printf("janus: %s in chevoz's window\n", cue);
	else if (!mcp && !gdb) printf("janus: %s, %s frames; the last frame: %s\n", cue, frames, frame);
	fflush(stdout);
	child_end end;
	rc = run_attached(args, &end);
	if (!end.started) {
		fprintf(stderr, "janus: %s did not start\n", args[0]);
		rc = 2;
	} else if (end.crashed) {
		char why[32];
		crash_text(&end, why, sizeof(why));
		fprintf(stderr, "janus: %s stopped with %s\n", args[0], why);
		rc = 2;
	}

out:
	free_emu_paths(&emu);
	free(cue); free(frame); free(out_dir); free(build_dir); free(disc_dir); free(hint);
	return rc;
}

/* ---- main ---- */

static void print_usage(FILE *f)
{
	fprintf(f, "usage: janus new <folder> [--2d] [--title <text>]\n");
	fprintf(f, "       janus add <library> [<project folder>]\n");
	fprintf(f, "       janus check [<project folder>] [--accept] [--config <emulator.ini>] [--disc <cue>]\n");
	fprintf(f, "       janus framecheck <expected.json> [<frame.png> [--diff <out.png>] [--report <folder>]]\n");
	fprintf(f, "       janus run [<project folder>] [--config <emulator.ini>] [--preset <name>] [--disc <cue, folder or ELF>]\n");
	fprintf(f, "                 [--frames <n>] [--png <file>] [--input <file.json>] | [--gdb <port>] | [--mcp] | [--window]\n");
	fprintf(f, "       janus --version\n");
	fprintf(f, "       janus --help\n");
}

int main(int c_argc, char **c_argv)
{
#ifdef _WIN32
	/* argv from the CRT is in the ANSI code page; non-ASCII becomes '?'.
	   GetCommandLineW + CommandLineToArgvW keeps the wide string intact. */
	(void)c_argc;
	(void)c_argv;
	int argc = 0;
	LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!wargv) return 2;

	char **argv = (char **)malloc((size_t)argc * sizeof(char *));
	if (!argv) { LocalFree(wargv); return 2; }
	for (int i = 0; i < argc; i++) {
		int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
		if (n <= 0) {
			for (int j = 0; j < i; j++) free(argv[j]);
			free(argv); LocalFree(wargv);
			return 2;
		}
		argv[i] = (char *)malloc((size_t)n);
		if (!argv[i]) {
			for (int j = 0; j < i; j++) free(argv[j]);
			free(argv); LocalFree(wargv);
			return 2;
		}
		WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], n, NULL, NULL);
	}
	LocalFree(wargv);
#else
	int argc = c_argc;
	char **argv = c_argv;
#endif

	int rc = 1;
	char *name = NULL, *title = NULL, *folder_copy = NULL, *tpl_path = NULL, *root = NULL;

	if (argc < 2) {
		print_usage(stderr);
		rc = 2;
		goto done;
	}

	const char *cmd = argv[1];

	if (strcmp(cmd, "--version") == 0) {
		printf("janus %s, Janus SDK %s\n", JANUS_TOOL_VERSION, JANUS_SDK_VERSION);
		rc = 0;
		goto done;
	}

	if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "help") == 0) {
		print_usage(stdout);
		rc = 0;
		goto done;
	}

	if (strcmp(cmd, "new") == 0) {
		/* parse: new <folder> [--2d] [--title <text>] */
		const char *folder = NULL;
		const char *title_arg = NULL;
		int with_2d = 0;

		for (int i = 2; i < argc; i++) {
			if (strcmp(argv[i], "--title") == 0) {
				if (i + 1 >= argc) {
					fprintf(stderr, "janus: --title requires a value\n");
					rc = 2;
					goto done;
				}
				title_arg = argv[++i];
			} else if (strcmp(argv[i], "--2d") == 0) {
				with_2d = 1;
			} else if (argv[i][0] == '-' && argv[i][1] != '\0') {
				fprintf(stderr, "janus: unknown option %s\n", argv[i]);
				rc = 2;
				goto done;
			} else {
				if (folder) {
					fprintf(stderr, "janus: multiple folders\n");
					rc = 2;
					goto done;
				}
				folder = argv[i];
			}
		}

		if (!folder) {
			fprintf(stderr, "janus: new requires a folder\n");
			rc = 2;
			goto done;
		}

		root = get_root();
		if (!root) {
			fprintf(stderr, "janus: cannot determine executable path\n");
			goto done;
		}

		tpl_path = str_join(root, "share/janus/template");
		if (!tpl_path) goto done;

		if (!path_is_dir(tpl_path)) {
			fprintf(stderr, "janus: no template in %s: is this an installed Janus?\n", tpl_path);
			goto done;
		}

		folder_copy = str_dup(folder);
		if (!folder_copy) goto done;
		strip_trailing_sep(folder_copy);

		name = last_component(folder_copy);
		if (!name) goto done;

		size_t nlen = strlen(name);
		int name_ok = (nlen >= 1 && nlen <= 64) && isalpha((unsigned char)name[0]);
		if (name_ok) {
			for (size_t i = 1; i < nlen; i++) {
				unsigned char c = (unsigned char)name[i];
				if (!isalnum(c) && c != '_' && c != '-') { name_ok = 0; break; }
			}
		}
		if (!name_ok) {
			fprintf(stderr, "janus: invalid project name %s\n", name);
			goto done;
		}

		if (title_arg) {
			title = str_dup(title_arg);
		} else {
			title = to_upper_ascii(name);
		}
		if (!title) goto done;

		size_t tlen = strlen(title);
		int title_ok = (tlen >= 1 && tlen <= 112);
		if (title_ok) {
			for (size_t i = 0; i < tlen; i++) {
				unsigned char c = (unsigned char)title[i];
				if (c == '"' || c == '\\' || c < 0x20 || c == 0x7F) { title_ok = 0; break; }
			}
		}
		if (!title_ok) {
			fprintf(stderr, "janus: invalid title\n");
			goto done;
		}

		if (path_exists(folder_copy)) {
			if (!path_is_dir(folder_copy)) {
				fprintf(stderr, "janus: %s exists and is not empty\n", folder_copy);
				goto done;
			}
			probe_ctx pc;
			pc.found = 0;
			list_dir(folder_copy, probe_cb, &pc);
			if (pc.found) {
				fprintf(stderr, "janus: %s exists and is not empty\n", folder_copy);
				goto done;
			}
		}

		collect_ctx ctx;
		memset(&ctx, 0, sizeof(ctx));
		ctx.template_root = tpl_path;
		ctx.project_name = name;
		ctx.title = title;
		ctx.root_text = root;

		if (list_dir(tpl_path, collect_cb, &ctx) != 0 || ctx.error) {
			if (!ctx.error)
				fprintf(stderr, "janus: error reading template\n");
			free_entries(&ctx);
			goto done;
		}

		/* --2d (#20): the same project with template-2d's files over it, a sprite moved with the pad */
		if (with_2d) {
			char *tpl_2d = str_join(root, "share/janus/template-2d");
			if (!tpl_2d) {
				free_entries(&ctx);
				goto done;
			}
			ctx.template_root = tpl_2d;
			int listed = path_is_dir(tpl_2d) && list_dir(tpl_2d, collect_cb, &ctx) == 0 && !ctx.error;
			if (!listed) fprintf(stderr, "janus: error reading the template in %s\n", tpl_2d);
			free(tpl_2d);
			if (!listed) {
				free_entries(&ctx);
				goto done;
			}
		}

		if (!path_exists(folder_copy)) {
			if (make_dir(folder_copy) != 0) {
				fprintf(stderr, "janus: cannot create %s\n", folder_copy);
				free_entries(&ctx);
				goto done;
			}
		}

		for (size_t i = 0; i < ctx.nfiles; i++) {
			char *dest = str_join(folder_copy, ctx.files[i].rel_path);
			if (!dest) {
				fprintf(stderr, "janus: memory error\n");
				free_entries(&ctx);
				goto done;
			}

			char *tmp = str_dup(dest);
			if (!tmp) {
				free(dest);
				free_entries(&ctx);
				goto done;
			}
			for (char *p = tmp + 1; *p; p++) {
				if (*p == '/') {
					*p = '\0';
					if (!path_is_dir(tmp)) {
						if (make_dir(tmp) != 0) {
							fprintf(stderr, "janus: cannot create directory %s\n", tmp);
							free(tmp); free(dest);
							free_entries(&ctx);
							goto done;
						}
					}
					*p = '/';
				}
			}
			free(tmp);

			FILE *f = open_wb(dest);
			if (!f) {
				fprintf(stderr, "janus: cannot write %s\n", dest);
				free(dest);
				free_entries(&ctx);
				goto done;
			}
			int write_ok = 1;
			if (ctx.files[i].size > 0 &&
			    fwrite(ctx.files[i].data, 1, ctx.files[i].size, f) != ctx.files[i].size) {
				write_ok = 0;
			}
			if (fclose(f) != 0) {
				write_ok = 0;
			}
			if (!write_ok) {
				fprintf(stderr, "janus: write error %s\n", dest);
				free(dest);
				free_entries(&ctx);
				goto done;
			}
			free(dest);
		}

		printf("Created %s in %s\n\n  cd %s\n  cmake --preset saturn\n  cmake --build --preset saturn\n",
		       name, folder_copy, folder_copy);
		free_entries(&ctx);
		rc = 0;
		goto done;
	}

	if (strcmp(cmd, "add") == 0) {
		/* parse: add <library> [<project folder>] */
		const char *lib = NULL;
		const char *folder = NULL;

		for (int i = 2; i < argc; i++) {
			if (argv[i][0] == '-' && argv[i][1] != '\0') {
				fprintf(stderr, "janus: unknown option %s\n", argv[i]);
				rc = 2;
				goto done;
			} else {
				if (!lib) {
					lib = argv[i];
				} else if (!folder) {
					folder = argv[i];
				} else {
					fprintf(stderr, "janus: too many arguments\n");
					rc = 2;
					goto done;
				}
			}
		}

		if (!lib) {
			print_usage(stderr);
			rc = 2;
			goto done;
		}

		root = get_root();
		if (!root) {
			fprintf(stderr, "janus: cannot determine executable path\n");
			goto done;
		}

		if (!folder) folder = ".";

		rc = cmd_add(root, lib, folder);
		goto done;
	}

	if (strcmp(cmd, "framecheck") == 0) {
		rc = cmd_framecheck(argc, argv);
		goto done;
	}

	if (strcmp(cmd, "check") == 0) {
		root = get_root();
		if (!root) {
			fprintf(stderr, "janus: cannot determine executable path\n");
			goto done;
		}
		rc = cmd_check(root, argc, argv);
		goto done;
	}

	if (strcmp(cmd, "run") == 0) {
		root = get_root();
		if (!root) {
			fprintf(stderr, "janus: cannot determine executable path\n");
			goto done;
		}
		rc = cmd_run(root, argc, argv);
		goto done;
	}

	fprintf(stderr, "janus: unknown command %s\n", cmd);
	rc = 2;

done:
	free(name);
	free(title);
	free(folder_copy);
	free(tpl_path);
	free(root);
#ifdef _WIN32
	for (int i = 0; i < argc; i++) free(argv[i]);
	free(argv);
#endif
	return rc;
}