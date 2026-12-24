/**
 *    Name:         launcher.c
 *    Description:  What janus-current/bin holds, under the name of each program of a package (#43): it runs the current
 *                  version's program of its own name, so the folder on PATH is the same after an update or a rollback.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    janus update never replaces a launcher (Windows doesn't let the one that is running be written), so what it
 *    does must hold for every version to come: the first line of ../current.txt is a folder beside janus-current, and
 *    the program is its bin/<own name> (update.c).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define CURRENT_LIMIT 4096
/* What a shell gives when a program can't be run. */
#define CANNOT_RUN 126

#ifdef _WIN32
/* Ctrl+C reaches every program of the console: the one running decides, and the launcher waits for it. */
static BOOL WINAPI leave_it_to_the_program(DWORD event)
{
	return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}
#endif

int main(int c_argc, char **c_argv)
{
	int argc = 0, rc = CANNOT_RUN;
	char **argv = utf8_arguments(c_argc, c_argv, &argc);
	char *exe = get_exe_path(), *name = exe ? last_component(exe) : NULL, *place = get_root();
	char *file = place ? str_join(place, "current.txt") : NULL, *text = NULL, *program = NULL;
	size_t size;
	if (!argv || !name || !file) {
		fprintf(stderr, "janus launcher: cannot tell where it is\n");
		goto out;
	}
	text = read_text(file, CURRENT_LIMIT, &size);
	if (text) text[strcspn(text, "\r\n")] = '\0';
	if (!text || !*text || strcmp(text, ".") == 0 || strcmp(text, "..") == 0 || strpbrk(text, "/\\:")) {
		fprintf(stderr, "%s: %s doesn't name the current Janus: run janus use <version> with an installed version's own "
			"bin/janus\n", name, file);
		goto out;
	}
	char *slash = strrchr(place, '/');
	if (slash) *slash = '\0';
	char *folder = str_join(place, text), *bin = folder ? str_join(folder, "bin") : NULL;
	program = bin ? str_join(bin, name) : NULL;
	free(folder);
	free(bin);
	if (!program || !path_exists(program)) {
		fprintf(stderr, "%s: the current Janus, %s, has no %s\n", name, text, program ? program : name);
		goto out;
	}
	/* The program under its own path: GCC and CMake find their folders from it. */
	char **args = (char **)malloc(((size_t)argc + 2) * sizeof(*args));
	if (!args) goto out;
	args[0] = program;
	for (int i = 1; i < argc; i++) args[i] = argv[i];
	args[argc > 0 ? argc : 1] = NULL;
#ifdef _WIN32
	SetConsoleCtrlHandler(leave_it_to_the_program, TRUE);
	child_end end;
	rc = run_attached(args, &end);
	/* A crash is given on as the program's own end, for whoever ran it. */
	if (end.crashed) ExitProcess((UINT)end.code);
	if (!end.started) rc = CANNOT_RUN;
	int started = end.started;
#else
	/* In this one's place, so signals and its end are the program's own; it comes back only when it can't. */
	execv(program, args);
	int started = 0;
#endif
	free(args);
	if (!started) fprintf(stderr, "%s: %s did not start\n", name, program);
out:
	free(text);
	free(file);
	free(place);
	free(name);
	free(exe);
	free(program);
	free_arguments(argc, argv);
	return rc;
}
