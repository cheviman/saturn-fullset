/**
 *    Name:         host.c
 *    Description:  What the SDK's command line asks of the operating system: files and folders by UTF-8 paths, the
 *                  folder Janus is installed in, and a program run as a child. Taken from janus.c line for line (#43),
 *                  so the launcher and the updater use the same.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     01-01-2027 (0.1.1: a folder's names in their order on every system, #1271)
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
#include <wchar.h>
#else
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <spawn.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/file.h>
extern char **environ;
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

#include "host.h"

/* ---- string helpers ---- */

char *str_dup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = (char *)malloc(n);
	if (p) memcpy(p, s, n);
	return p;
}

char *str_join(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b);
	char *p = (char *)malloc(la + lb + 2);
	if (!p) return NULL;
	memcpy(p, a, la);
	p[la] = '/';
	memcpy(p + la + 1, b, lb + 1);
	return p;
}

void strip_trailing_sep(char *s)
{
	size_t len = strlen(s);
	while (len > 0 && (s[len - 1] == '/' || s[len - 1] == '\\')) {
		s[len - 1] = '\0';
		len--;
	}
}

char *last_component(const char *path)
{
	const char *p = path + strlen(path) - 1;
	while (p > path) {
		if (*p == '/' || *p == '\\') break;
		p--;
	}
	if (*p == '/' || *p == '\\') p++;
	return str_dup(p);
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

/* Windows' file calls take a path of up to MAX_PATH (260) characters, a folder's up to 248, unless it is written
   from the root with \\?\ in front, which switches off every reading of it ('/', "..", a relative path): so a long
   one is made whole first. */
#define LONG_PATH 248
#define LONG_PREFIX L"\\\\?\\"
#define LONG_PREFIX_LENGTH 4

static int path_to_wide(const char *utf8, wchar_t **out)
{
	wchar_t *w = NULL;
	if (utf8_to_wide(utf8, &w) != 0) return -1;
	if (wcslen(w) >= LONG_PATH && wcsncmp(w, L"\\\\", 2) != 0) {
		DWORD n = GetFullPathNameW(w, 0, NULL, NULL);
		wchar_t *full = n ? (wchar_t *)malloc(((size_t)n + LONG_PREFIX_LENGTH) * sizeof(wchar_t)) : NULL;
		if (!full) { free(w); return -1; }
		wmemcpy(full, LONG_PREFIX, LONG_PREFIX_LENGTH);
		DWORD got = GetFullPathNameW(w, n, full + LONG_PREFIX_LENGTH, NULL);
		free(w);
		if (got == 0 || got >= n) { free(full); return -1; }
		w = full;
	}
	*out = w;
	return 0;
}

int path_is_dir(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return 0;
	DWORD a = GetFileAttributesW(w);
	free(w);
	return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
}

int path_exists(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return 0;
	DWORD a = GetFileAttributesW(w);
	free(w);
	return a != INVALID_FILE_ATTRIBUTES;
}

int make_dir(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;
	int ok = CreateDirectoryW(w, NULL) ? 0 : -1;
	free(w);
	return ok;
}

FILE *open_rb(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return NULL;
	FILE *f = _wfopen(w, L"rb");
	free(w);
	return f;
}

FILE *open_wb(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return NULL;
	FILE *f = _wfopen(w, L"wb");
	free(w);
	return f;
}

/* Each name in the order the system gives them: list_dir puts them in theirs. */
static int read_dir(const char *path, dir_cb cb, void *user)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;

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

char *get_exe_path(void)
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

int path_is_dir(const char *path)
{
	struct stat st;
	if (stat(path, &st) != 0) return 0;
	return S_ISDIR(st.st_mode);
}

int path_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

int make_dir(const char *path)
{
	return mkdir(path, 0777);
}

FILE *open_rb(const char *path)
{
	return fopen(path, "rb");
}

FILE *open_wb(const char *path)
{
	return fopen(path, "wb");
}

/* Each name in the order the system gives them: list_dir puts them in theirs. */
static int read_dir(const char *path, dir_cb cb, void *user)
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

char *get_exe_path(void)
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

unsigned char *read_file(const char *path, size_t *out_size)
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

/* ---- root resolution: the folder above the executable's directory ---- */

char *get_root(void)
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

int is_absolute(const char *p)
{
	if (p[0] == '/' || p[0] == '\\') return 1;
	return isalpha((unsigned char)p[0]) && p[1] == ':';
}

/* NTSTATUS's severity is its top two bits, and an error's are both set; 0xC in the top nibble with the customer bit
   (0x2) clear is a system error status, the codes Windows ends a crashed process with (0xC0000005 access
   violation, 0xC00000FD stack overflow, 0xC0000409 fast fail). exit(-1)'s 0xFFFFFFFF is not one: it is an exit. */
#define NTSTATUS_ERROR_NIBBLE 0xCul
#define NTSTATUS_NIBBLE_SHIFT 28

/* "0xC0000005" or "signal 11": what stopped a crashed child. */
void crash_text(const child_end *e, char *buf, size_t size)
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
int run_process(char *const *argv, child_end *end)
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

void remove_file(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return;
	_wremove(w);
	free(w);
}

/* The file's last write time, in the platform's units: only compared with another of the same call. */
int file_mtime(const char *path, unsigned long long *t)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;
	WIN32_FILE_ATTRIBUTE_DATA a;
	BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a);
	free(w);
	if (!ok) return -1;
	*t = ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
	return 0;
}
#else
void remove_file(const char *path)
{
	remove(path);
}

int run_process(char *const *argv, child_end *end)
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

int file_mtime(const char *path, unsigned long long *t)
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

int copy_file(const char *from, const char *to)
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

#ifdef _WIN32
/* Runs argv[0] with argv attached to janus's own standard input, output (or the file out) and error, so a client that speaks to janus
   over pipes (gdb's debug adapter reading "GDB: listening", an MCP client on stdin and stdout) speaks to the headless.
   The headless is in a job that closes with janus, so a debug adapter that ends janus ends the headless too: on
   POSIX, exec does the same by being the headless. Its exit code, or -1 when it did not start or crashed (end says
   which). */
static int run_in_job(char *const *argv, HANDLE out, child_end *end)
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
		si.hStdOutput = out ? out : GetStdHandle(STD_OUTPUT_HANDLE);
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

int run_attached(char *const *argv, child_end *end)
{
	return run_in_job(argv, NULL, end);
}
#else
int run_attached(char *const *argv, child_end *end)
{
	memset(end, 0, sizeof(*end));
	fflush(stdout);
	fflush(stderr);
	execv(argv[0], argv);
	return -1;
}
#endif

/* ---- what the updater and the project's move add (#43) ---- */

/* How long rename_folder goes on trying on Windows, and how often: a scanner that opens each new file holds one for
   well under a second. */
#define RENAME_TRIES 60
#define RENAME_WAIT_MS 250

#ifdef _WIN32

int path_type(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return 0;
	DWORD a = GetFileAttributesW(w);
	free(w);
	if (a == INVALID_FILE_ATTRIBUTES) return 0;
	if (a & FILE_ATTRIBUTE_REPARSE_POINT) return 'l';
	return (a & FILE_ATTRIBUTE_DIRECTORY) ? 'd' : 'f';
}

int is_executable(const char *path)
{
	(void)path;
	return 1;
}

int make_executable(const char *path)
{
	(void)path;
	return 0;
}

static int move_over(const char *from, const char *to, DWORD flags)
{
	wchar_t *f = NULL, *t = NULL;
	int rc = -1;
	if (path_to_wide(from, &f) == 0 && path_to_wide(to, &t) == 0) rc = MoveFileExW(f, t, flags) ? 0 : -1;
	free(f);
	free(t);
	return rc;
}

int replace_file(const char *from, const char *to)
{
	return move_over(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

int rename_folder(const char *from, const char *to)
{
	for (int i = 0; i < RENAME_TRIES; i++) {
		if (move_over(from, to, MOVEFILE_WRITE_THROUGH) == 0) return 0;
		DWORD why = GetLastError();
		if (path_exists(to) || (why != ERROR_ACCESS_DENIED && why != ERROR_SHARING_VIOLATION)) return -1;
		Sleep(RENAME_WAIT_MS);
	}
	return -1;
}

/* NtFlushBuffersFileEx (Windows 8; ntifs.h, in ntdll.dll): FlushFileBuffers without its last step, the drive's own cache
   to the disk, which on a hard disk takes some 100 ms a file: ten minutes for a package's 6000 (24-12-2026). */
#define FLUSH_WITHOUT_SYNC 0x00000002ul
typedef LONG (NTAPI *flush_ex)(HANDLE file, ULONG flags, void *parameters, ULONG parameters_size, void *status);

void write_out(const char *path)
{
	static flush_ex flush;
	void *status[2] = { NULL, NULL };	/* an IO_STATUS_BLOCK: a pointer's size and another's */
	wchar_t *w = NULL;
	if (!flush) flush = (flush_ex)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtFlushBuffersFileEx");
	if (!flush || path_to_wide(path, &w) != 0) return;
	HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, 0, NULL);
	free(w);
	if (h == INVALID_HANDLE_VALUE) return;
	flush(h, FLUSH_WITHOUT_SYNC, NULL, 0, status);
	CloseHandle(h);
}

void flush_file(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return;
	HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, 0, NULL);
	free(w);
	if (h == INVALID_HANDLE_VALUE) return;
	FlushFileBuffers(h);
	CloseHandle(h);
}

void flush_all(const char *last)
{
	flush_file(last);
}

/* Deletes one entry, a read-only one too; a link to a folder is a folder to Windows. */
static int remove_one(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;
	DWORD a = GetFileAttributesW(w);
	int rc = 0;
	if (a != INVALID_FILE_ATTRIBUTES) {
		if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(w, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
		rc = -1;
		for (int i = 0; i < RENAME_TRIES && rc != 0; i++) {
			if ((a & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryW(w) : DeleteFileW(w)) rc = 0;
			else if (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) rc = 0;
			else Sleep(RENAME_WAIT_MS);
		}
	}
	free(w);
	return rc;
}

char *absolute_path(const char *path)
{
	wchar_t *w = NULL;
	char *out = NULL;
	if (utf8_to_wide(path, &w) != 0) return NULL;
	DWORD n = GetFullPathNameW(w, 0, NULL, NULL);
	wchar_t *full = n ? (wchar_t *)malloc((size_t)n * sizeof(wchar_t)) : NULL;
	if (full) {
		DWORD got = GetFullPathNameW(w, n, full, NULL);
		int len = (got > 0 && got < n) ? WideCharToMultiByte(CP_UTF8, 0, full, -1, NULL, 0, NULL, NULL) : 0;
		out = len > 0 ? (char *)malloc((size_t)len) : NULL;
		if (out) {
			WideCharToMultiByte(CP_UTF8, 0, full, -1, out, len, NULL, NULL);
			for (char *c = out; *c; c++)
				if (*c == '\\') *c = '/';
		}
	}
	free(full);
	free(w);
	return out;
}

int lock_file(const char *path)
{
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;
	/* No sharing: a second open fails until this process ends, which closes the handle however it ends. */
	HANDLE h = CreateFileW(w, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	DWORD why = GetLastError();
	free(w);
	if (h != INVALID_HANDLE_VALUE) return 0;
	return why == ERROR_SHARING_VIOLATION ? 1 : -1;
}

char *find_program(const char *name)
{
	wchar_t *w = NULL, found[4096];
	if (utf8_to_wide(name, &w) != 0) return NULL;
	/* PATH alone: SearchPathW with no folder given looks in the current folder too, where a program of a downloaded
	   project could wait under this name. */
	DWORD n = GetEnvironmentVariableW(L"PATH", NULL, 0);
	wchar_t *path = n ? (wchar_t *)malloc((size_t)n * sizeof(wchar_t)) : NULL;
	char *out = NULL;
	if (path && GetEnvironmentVariableW(L"PATH", path, n) < n) {
		DWORD got = SearchPathW(path, w, L".exe", sizeof(found) / sizeof(found[0]), found, NULL);
		int len = (got > 0 && got < sizeof(found) / sizeof(found[0]))
			? WideCharToMultiByte(CP_UTF8, 0, found, -1, NULL, 0, NULL, NULL) : 0;
		out = len > 0 ? (char *)malloc((size_t)len) : NULL;
		if (out) WideCharToMultiByte(CP_UTF8, 0, found, -1, out, len, NULL, NULL);
	}
	free(path);
	free(w);
	return out;
}

int run_to_file(char *const *argv, const char *out, child_end *end)
{
	wchar_t *w = NULL;
	SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
	memset(end, 0, sizeof(*end));
	if (path_to_wide(out ? out : "NUL", &w) != 0) return -1;
	HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ, &sa, out ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
		NULL);
	free(w);
	if (h == INVALID_HANDLE_VALUE) return -1;
	int rc = run_in_job(argv, h, end);
	CloseHandle(h);
	return rc;
}

void set_env(const char *name, const char *value)
{
	wchar_t *n = NULL, *v = NULL;
	if (utf8_to_wide(name, &n) == 0 && utf8_to_wide(value, &v) == 0) SetEnvironmentVariableW(n, v);
	free(n);
	free(v);
}

char **utf8_arguments(int c_argc, char **c_argv, int *argc)
{
	(void)c_argc;
	(void)c_argv;
	int count = 0;
	LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &count);
	if (!wargv) return NULL;
	char **argv = (char **)calloc((size_t)count + 1, sizeof(char *));
	for (int i = 0; argv && i < count; i++) {
		int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
		argv[i] = n > 0 ? (char *)malloc((size_t)n) : NULL;
		if (!argv[i]) {
			free_arguments(i, argv);
			argv = NULL;
			break;
		}
		WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], n, NULL, NULL);
	}
	LocalFree(wargv);
	*argc = argv ? count : 0;
	return argv;
}

void free_arguments(int argc, char **argv)
{
	if (!argv) return;
	for (int i = 0; i < argc; i++) free(argv[i]);
	free(argv);
}

#else /* POSIX */

int path_type(const char *path)
{
	struct stat st;
	if (lstat(path, &st) != 0) return 0;
	if (S_ISLNK(st.st_mode)) return 'l';
	if (S_ISDIR(st.st_mode)) return 'd';
	return S_ISREG(st.st_mode) ? 'f' : '?';
}

int is_executable(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && (st.st_mode & S_IXUSR) != 0;
}

int make_executable(const char *path)
{
	return chmod(path, 0755);
}

int replace_file(const char *from, const char *to)
{
	return rename(from, to);
}

int rename_folder(const char *from, const char *to)
{
	/* rename() takes an empty folder's place without a word: what is there stays there. */
	if (path_type(to) != 0) return -1;
	return rename(from, to);
}

void flush_file(const char *path)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0) return;
#ifdef F_FULLFSYNC
	/* macOS's fsync leaves what it wrote in the drive's own cache. */
	if (fcntl(fd, F_FULLFSYNC) == 0) { close(fd); return; }
#endif
	fsync(fd);
	close(fd);
}

void write_out(const char *path)
{
	(void)path;
}

void flush_all(const char *last)
{
	sync();
	flush_file(last);
}

static int remove_one(const char *path)
{
	return (remove(path) == 0 || errno == ENOENT) ? 0 : -1;
}

char *absolute_path(const char *path)
{
	return realpath(path, NULL);
}

int lock_file(const char *path)
{
	/* flock's lock belongs to the open file, which the programs janus starts inherit: a cmake still unpacking after its
	   janus was killed holds it, so the next update can't delete the folder under it. */
	int fd = open(path, O_RDWR | O_CREAT, 0666);
	if (fd < 0) return -1;
	if (flock(fd, LOCK_EX | LOCK_NB) == 0) return 0;
	int why = errno;
	close(fd);
	return why == EWOULDBLOCK ? 1 : -1;
}

char *find_program(const char *name)
{
	const char *path = getenv("PATH");
	while (path && *path) {
		size_t n = strcspn(path, ":");
		/* An empty entry is the current folder, where a program of a downloaded project could wait under this name. */
		if (n > 0 && path[0] == '/') {
			char *folder = (char *)malloc(n + 1);
			if (!folder) return NULL;
			memcpy(folder, path, n);
			folder[n] = '\0';
			char *full = str_join(folder, name);
			free(folder);
			if (full && access(full, X_OK) == 0 && !path_is_dir(full)) return full;
			free(full);
		}
		path += n;
		if (*path == ':') path++;
	}
	return NULL;
}

int run_to_file(char *const *argv, const char *out, child_end *end)
{
	pid_t pid;
	int status, rc = -1;
	posix_spawn_file_actions_t actions;
	memset(end, 0, sizeof(*end));
	fflush(stdout);
	if (posix_spawn_file_actions_init(&actions) != 0) return -1;
	if (posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, out ? out : "/dev/null", O_WRONLY | O_CREAT | O_TRUNC, 0666) == 0
			&& posix_spawn(&pid, argv[0], &actions, NULL, argv, environ) == 0) {
		end->started = 1;
		if (waitpid(pid, &status, 0) >= 0) {
			if (WIFSIGNALED(status)) {
				end->crashed = 1;
				end->code = (unsigned long)WTERMSIG(status);
			} else if (WIFEXITED(status)) {
				end->code = (unsigned long)WEXITSTATUS(status);
				rc = WEXITSTATUS(status);
			}
		}
	}
	posix_spawn_file_actions_destroy(&actions);
	return rc;
}

void set_env(const char *name, const char *value)
{
	setenv(name, value, 1);
}

char **utf8_arguments(int c_argc, char **c_argv, int *argc)
{
	*argc = c_argc;
	return c_argv;
}

void free_arguments(int argc, char **argv)
{
	(void)argc;
	(void)argv;
}

#endif

char *read_text(const char *path, size_t limit, size_t *out_size)
{
	FILE *f = open_rb(path);
	if (!f) return NULL;
	size_t room = 4096, total = 0;
	char *buf = (char *)malloc(room + 1);
	while (buf) {
		total += fread(buf + total, 1, room - total, f);
		if (total < room) break;
		/* limit is a small constant of the caller's: neither sum can wrap. */
		size_t more = room * 2 < limit + 1 ? room * 2 : limit + 1;
		char *bigger = more > room ? (char *)realloc(buf, more + 1) : NULL;
		if (!bigger) { free(buf); buf = NULL; break; }
		buf = bigger;
		room = more;
	}
	if (buf && (ferror(f) || total > limit)) { free(buf); buf = NULL; }
	fclose(f);
	if (!buf) return NULL;
	buf[total] = '\0';
	*out_size = total;
	return buf;
}

int write_file_whole(const char *path, const void *data, size_t size)
{
	size_t n = strlen(path);
	char *part = (char *)malloc(n + sizeof(".part"));
	if (!part) return -1;
	memcpy(part, path, n);
	memcpy(part + n, ".part", sizeof(".part"));
	int rc = -1;
	FILE *f = open_wb(part);
	if (f) {
		rc = (size == 0 || fwrite(data, 1, size, f) == size) ? 0 : -1;
		if (fclose(f) != 0) rc = -1;
	}
	if (rc == 0) {
		/* On the disk before its name is: without it, a power cut could leave the new name with no contents. */
		flush_file(part);
		rc = replace_file(part, path);
	}
	if (rc != 0) remove_file(part);
	free(part);
	return rc;
}

int write_new_file(const char *path, const void *data, size_t size)
{
	int rc = 0;
#ifdef _WIN32
	wchar_t *w = NULL;
	if (path_to_wide(path, &w) != 0) return -1;
	/* A link that points nowhere is something there too: without the flag the file would be made at its other end. */
	HANDLE h = CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
	DWORD why = GetLastError(), done = 0;
	free(w);
	if (h == INVALID_HANDLE_VALUE) return why == ERROR_FILE_EXISTS || why == ERROR_ALREADY_EXISTS ? 1 : -1;
	if (size > 0xFFFFFFFFu || !WriteFile(h, data, (DWORD)size, &done, NULL) || done != size) rc = -1;
	if (!CloseHandle(h)) rc = -1;
#else
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
	if (fd < 0) return errno == EEXIST ? 1 : -1;
	for (size_t done = 0; rc == 0 && done < size; ) {
		ssize_t n = write(fd, (const char *)data + done, size - done);
		if (n > 0) done += (size_t)n;
		else if (n == 0 || errno != EINTR) rc = -1;
	}
	if (close(fd) != 0) rc = -1;
#endif
	if (rc != 0) remove_file(path);
	return rc;
}

static int is_separator(char c)
{
#ifdef _WIN32
	if (c == '\\') return 1;
#endif
	return c == '/';
}

/* The name of a device on Windows, in any folder and with any extension: NUL.bin is NUL. */
static int is_device_name(const char *name, size_t n)
{
	static const char *const NAMES[] = { "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$", "COM", "LPT" };
	/* COM1 to COM9, and the three digits written high, which Windows takes too. */
	static const char *const NUMBERS[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3" };
	size_t base = 0;
	while (base < n && name[base] != '.') base++;
	while (base > 0 && name[base - 1] == ' ') base--;
	for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
		size_t length = strlen(NAMES[i]), k = 0;
		while (k < length && k < base && toupper((unsigned char)name[k]) == NAMES[i][k]) k++;
		if (k < length) continue;
		if (i < 6 && base == length) return 1;
		for (size_t d = 0; i >= 6 && d < sizeof(NUMBERS) / sizeof(NUMBERS[0]); d++)
			if (base - length == strlen(NUMBERS[d]) && memcmp(&name[length], NUMBERS[d], base - length) == 0) return 1;
	}
	return 0;
}

/* Why a folder's or a file's name isn't taken, or NULL. */
static const char *name_refused(const char *name, size_t n)
{
	if (n == 2 && memcmp(name, "..", 2) == 0) return "\"..\" isn't taken in it";
	for (size_t i = 0; i < n; i++)
		if ((unsigned char)name[i] < 0x20 || strchr(":\\<>\"|?*", name[i])) return "a name in it has a character that isn't taken (a drive, a stream, a wildcard)";
	if (name[n - 1] == '.' || name[n - 1] == ' ') return "a name in it ends in a dot or a space, which Windows leaves out";
	return is_device_name(name, n) ? "a name in it is a device's" : NULL;
}

/* What of path comes after folder, or NULL when it isn't under it. Windows' names are the same in either case; only
   ASCII's are looked at that way, and another spelling is refused, not let through. */
static const char *after_folder(const char *folder, const char *path)
{
	size_t n = strlen(folder), i;
	while (n > 0 && is_separator(folder[n - 1])) n--;
	for (i = 0; i < n; i++) {
		if (is_separator(folder[i]) && is_separator(path[i])) continue;
#ifdef _WIN32
		if (path[i] != '\0' && tolower((unsigned char)folder[i]) == tolower((unsigned char)path[i])) continue;
#endif
		if (folder[i] != path[i]) return NULL;
	}
	return is_separator(path[n]) ? &path[n + 1] : NULL;
}

char *path_within(const char *folder, const char *path, const char **why)
{
	const char *rest = path;
	*why = "no memory";
	if (is_separator(path[0]) && is_separator(path[1])) { *why = "a network or device path isn't taken"; return NULL; }
	char *root = absolute_path(folder);
	if (!root) { *why = "its folder isn't there"; return NULL; }
	if (is_separator(path[0]) || (isalpha((unsigned char)path[0]) && path[1] == ':')) {
		rest = after_folder(root, path);
		/* The folder as it was written, when a link is on the way to it (macOS's /tmp). */
		if (!rest && is_absolute(folder)) rest = after_folder(folder, path);
		if (!rest) { *why = "it is outside"; free(root); return NULL; }
	}
	size_t used = strlen(root);
	while (used > 0 && is_separator(root[used - 1])) used--;
	char *out = (char *)malloc(used + strlen(rest) + 2);
	if (!out) { free(root); return NULL; }
	memcpy(out, root, used);
	out[used] = '\0';
	free(root);
	/* The last name's type, or a folder's while it is only the folder. */
	int type = 'd';
	size_t names = 0;
	const char *bad = NULL;
	while (!bad && *rest) {
		size_t n = 0;
		while (rest[n] != '\0' && !is_separator(rest[n])) n++;
		if (n > 0 && !(n == 1 && rest[0] == '.')) {
			bad = name_refused(rest, n);
			if (!bad && type != 'd') bad = "a folder in it isn't there";
			if (bad) break;
			out[used++] = '/';
			memcpy(&out[used], rest, n);
			out[used += n] = '\0';
			names++;
			type = path_type(out);
			if (type == 'l') bad = "a link is on the way";
		}
		rest += n;
		if (*rest) rest++;
	}
	if (!bad && names == 0) bad = "it names no file";
	if (bad) { *why = bad; free(out); return NULL; }
	*why = NULL;
	return out;
}

/* The names of a folder, read whole before anything in it is deleted. */
typedef struct {
	char **names;
	size_t count, room;
	int error;
} name_list;

static int name_list_cb(const char *name, int is_dir, void *user)
{
	name_list *l = (name_list *)user;
	(void)is_dir;
	if (l->count == l->room) {
		size_t room = l->room ? l->room * 2 : 32;
		char **names = room > l->room ? (char **)realloc(l->names, room * sizeof(*names)) : NULL;
		if (!names) { l->error = 1; return 1; }
		l->names = names;
		l->room = room;
	}
	l->names[l->count] = str_dup(name);
	if (!l->names[l->count]) { l->error = 1; return 1; }
	l->count++;
	return 0;
}

int remove_tree(const char *path)
{
	int type = path_type(path);
	if (type == 0) return 0;
	if (type != 'd') return remove_one(path);
	name_list l = { NULL, 0, 0, 0 };
	int rc = (list_dir(path, name_list_cb, &l) != 0 || l.error) ? -1 : 0;
	for (size_t i = 0; i < l.count; i++) {
		char *full = rc == 0 ? str_join(path, l.names[i]) : NULL;
		if (!full || remove_tree(full) != 0) rc = -1;
		free(full);
		free(l.names[i]);
	}
	free(l.names);
	return rc == 0 ? remove_one(path) : -1;
}

/* A folder's names, kept until all are read. */
struct dir_names {
	struct dir_name { char *name; int is_dir; } *item;
	size_t count, room;
	int failed;
};

static int keep_name(const char *name, int is_dir, void *user)
{
	struct dir_names *l = (struct dir_names *)user;
	if (l->count == l->room) {
		size_t room = l->room ? l->room * 2 : 32;
		struct dir_name *item = (struct dir_name *)realloc(l->item, room * sizeof(*item));
		if (!item) { l->failed = 1; return 1; }
		l->item = item;
		l->room = room;
	}
	size_t size = strlen(name) + 1;
	char *copy = (char *)malloc(size);
	if (!copy) { l->failed = 1; return 1; }
	memcpy(copy, name, size);
	l->item[l->count].name = copy;
	l->item[l->count++].is_dir = is_dir;
	return 0;
}

static int by_dir_name(const void *a, const void *b)
{
	return strcmp(((const struct dir_name *)a)->name, ((const struct dir_name *)b)->name);
}

/* By their bytes: a file system gives its own order (ext4's goes by a hash with a seed of each disk's), and what
   janus prints or writes from a folder has to be the same on every computer (#1271). */
int list_dir(const char *path, dir_cb cb, void *user)
{
	struct dir_names l = { 0 };
	int ret = read_dir(path, keep_name, &l);
	if (l.failed) ret = -1;
	if (ret == 0 && l.count) {
		qsort(l.item, l.count, sizeof(*l.item), by_dir_name);
		for (size_t i = 0; i < l.count; i++)
			if (cb(l.item[i].name, l.item[i].is_dir, user) != 0) break;
	}
	for (size_t i = 0; i < l.count; i++) free(l.item[i].name);
	free(l.item);
	return ret;
}
