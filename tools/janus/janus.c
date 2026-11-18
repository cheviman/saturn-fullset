/**
 *    Name:         janus.c
 *    Description:  The SDK's command line: janus new makes a project from the installed template.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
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

	size_t wlen = wcslen(w);
	wchar_t *pat = (wchar_t *)malloc((wlen + 2) * sizeof(wchar_t));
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

	if (ctx->nfiles == ctx->capfiles) {
		size_t nc = ctx->capfiles ? ctx->capfiles * 2 : 16;
		tpl_entry *nf = (tpl_entry *)realloc(ctx->files, nc * sizeof(tpl_entry));
		if (!nf) {
			fprintf(stderr, "janus: memory error\n");
			free(data);
			free(full);
			ctx->error = 1;
			return 1;
		}
		ctx->files = nf;
		ctx->capfiles = nc;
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

/* ---- main ---- */

static void print_usage(FILE *f)
{
	fprintf(f, "usage: janus new <folder> [--title <text>]\n");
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
		printf("janus 0.1.0\n");
		rc = 0;
		goto done;
	}

	if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "help") == 0) {
		print_usage(stdout);
		rc = 0;
		goto done;
	}

	if (strcmp(cmd, "new") != 0) {
		fprintf(stderr, "janus: unknown command %s\n", cmd);
		rc = 2;
		goto done;
	}

	/* parse: new <folder> [--title <text>] */
	const char *folder = NULL;
	const char *title_arg = NULL;

	for (int i = 2; i < argc; i++) {
		if (strcmp(argv[i], "--title") == 0) {
			if (i + 1 >= argc) {
				fprintf(stderr, "janus: --title requires a value\n");
				rc = 2;
				goto done;
			}
			title_arg = argv[++i];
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

	/* resolve the executable path → root */
	char *exe = get_exe_path();
	if (!exe) {
		fprintf(stderr, "janus: cannot determine executable path\n");
		goto done;
	}

	/* strip filename → bin dir → root */
	char *bin_dir = str_dup(exe);
	free(exe);
	if (!bin_dir) goto done;

	char *s1 = strrchr(bin_dir, '/');
	if (!s1) s1 = strrchr(bin_dir, '\\');
	if (s1) *s1 = '\0';

	root = str_dup(bin_dir);
	free(bin_dir);
	if (!root) goto done;

	char *s2 = strrchr(root, '/');
	if (!s2) s2 = strrchr(root, '\\');
	if (s2) *s2 = '\0';

	for (char *c = root; *c; c++) {
		if (*c == '\\') *c = '/';
	}
	strip_trailing_sep(root);

	/* template path */
	tpl_path = str_join(root, "share/janus/template");
	if (!tpl_path) goto done;

	if (!path_is_dir(tpl_path)) {
		fprintf(stderr, "janus: no template in %s: is this an installed Janus?\n", tpl_path);
		goto done;
	}

	/* project name */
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

	/* title */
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

	/* folder must not exist, or must be an empty directory */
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

	/* collect and render the entire template before writing anything */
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

	/* create the target folder (parent must already exist) */
	if (!path_exists(folder_copy)) {
		if (make_dir(folder_copy) != 0) {
			fprintf(stderr, "janus: cannot create %s\n", folder_copy);
			free_entries(&ctx);
			goto done;
		}
	}

	/* create subdirectories and write files */
	for (size_t i = 0; i < ctx.nfiles; i++) {
		char *dest = str_join(folder_copy, ctx.files[i].rel_path);
		if (!dest) {
			fprintf(stderr, "janus: memory error\n");
			free_entries(&ctx);
			goto done;
		}

		/* ensure parent subdirs exist (relative to folder_copy) */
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