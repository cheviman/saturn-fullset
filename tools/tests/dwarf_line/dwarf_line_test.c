/**
 *    Name:         dwarf_line_test.c
 *    Description:  satsym's path_absolute (tools/sym/dwarf_line.c): which names are absolute, and that it reads no byte
 *                  past a name's terminator (#916). Each name ends on the last byte of a readable page whose next page
 *                  can't be read, so one byte too many stops the program on any system, with no sanitizer.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: dwarf_line_test [--control]
 *    --control runs path_absolute as it was before #916, which must be caught reading past "".
 */

#ifndef _WIN32
// MAP_ANONYMOUS and sysconf, which -std=c11 alone hides on Linux and macOS.
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#endif

// The file itself and not its header: path_absolute is its own.
#include "dwarf_line.c"

#include <signal.h>
#include <stdio.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

static const char *volatile name_read = "";

// path_absolute before #916: name[1] ahead of name[0].
static bool path_absolute_before(const char *name) {
	if (name[0] == '/' || name[0] == '\\')
		return true;
	if (((const volatile char *)name)[1] == ':' &&
		((name[0] >= 'a' && name[0] <= 'z') || (name[0] >= 'A' && name[0] <= 'Z')))
		return true;
	return false;
}

// The read past the page: SIGSEGV, or SIGBUS on macOS. Windows' C runtime raises SIGSEGV for it too.
static void past_the_page(int number) {
	(void)number;
	printf("FAIL \"%s\": a byte past its terminator was read\n", name_read);
	fflush(stdout);
	_Exit(1);
}

// The first byte past a readable page, whose next page can't be read; NULL when the system gives none.
static char *page_end(void) {
#ifdef _WIN32
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	size_t page = info.dwPageSize;
	char *pages = (char *)VirtualAlloc(NULL, page * 2, MEM_RESERVE, PAGE_NOACCESS);
	if (pages == NULL || VirtualAlloc(pages, page, MEM_COMMIT, PAGE_READWRITE) == NULL)
		return NULL;
#else
	size_t page = (size_t)sysconf(_SC_PAGESIZE);
	char *pages = (char *)mmap(NULL, page * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (pages == MAP_FAILED || mprotect(pages + page, page, PROT_NONE) != 0)
		return NULL;
#endif
	return pages + page;
}

int main(int argc, char **argv) {
	static const struct {
		const char *name;
		bool absolute;
	} cases[] = {
		{ "C:/x", true }, { "c:\\x", true }, { "/x", true }, { "\\x", true }, { "C:", true },
		{ "x", false }, { "C", false }, { "1:/x", false }, { "xy", false }, { ":", false },
		{ "", false },
	};
	bool control = argc > 1 && strcmp(argv[1], "--control") == 0;
	bool (*absolute)(const char *) = control ? path_absolute_before : path_absolute;

	char *end = page_end();
	if (end == NULL) {
		printf("FAIL no page that can't be read\n");
		return 1;
	}
	signal(SIGSEGV, past_the_page);
#ifdef SIGBUS
	signal(SIGBUS, past_the_page);
#endif

	int wrong = 0;
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		size_t size = strlen(cases[i].name) + 1;
		char *name = end - size;
		memcpy(name, cases[i].name, size);
		name_read = cases[i].name;
		if (absolute(name) != cases[i].absolute) {
			printf("FAIL \"%s\": %s\n", cases[i].name, cases[i].absolute ? "not absolute" : "absolute");
			wrong++;
		}
	}
	if (wrong == 0)
		printf("ok   path_absolute: %u names, none read past its end\n", (unsigned)(sizeof(cases) / sizeof(cases[0])));
	return wrong != 0;
}
