/**
 *    Name:         run.c
 *    Description:  The disc maker started again, once for each of the disc's files (#1099): several at a time, each in a
 *                  process of its own, since what writes them was often a program with its state in globals.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners Saturn's maker (ports/saturn/maker/make_disc.c), whose author gives it here under this
 *    repository's MIT licence; there they ran one after another.
 */

#include "maker.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HANDLE process_t;
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
typedef pid_t process_t;
#endif

/* Past this many at a time a disc or a card is what they wait for; Windows waits for 64 at most. */
#define AT_ONCE_MAX 32
#define COMMAND_SIZE 32768    /* Windows' own limit */

static int processors(void)
{
#ifdef _WIN32
	SYSTEM_INFO system;

	GetSystemInfo(&system);
	return (int)system.dwNumberOfProcessors;
#else
	const long count = sysconf(_SC_NPROCESSORS_ONLN);

	return count > 0 ? (int)count : 1;
#endif
}

#ifdef _WIN32
/* One argument on a Windows command line, as the C runtime's own parser reads it back (backslashes doubled before a
   quote and at the end) */
static void command_argument(char *line, size_t size, const char *argument)
{
	size_t at = strlen(line);

	if (at && at + 1 < size)
		line[at++] = ' ';
	if (argument[0] && !strpbrk(argument, " \t\"\v\n"))
	{
		snprintf(line + at, size - at, "%s", argument);
		return;
	}
	if (at + 1 < size)
		line[at++] = '"';
	for (const char *letter = argument;; letter++)
	{
		size_t backslashes = 0;

		while (*letter == '\\')
			letter++, backslashes++;
		if (!*letter)
			backslashes *= 2;
		else if (*letter == '"')
			backslashes = backslashes * 2 + 1;
		while (backslashes-- && at + 1 < size)
			line[at++] = '\\';
		if (!*letter)
			break;
		if (at + 1 < size)
			line[at++] = *letter;
	}
	if (at + 1 < size)
		line[at++] = '"';
	line[at < size ? at : size - 1] = '\0';
}

/* The job the runs are in: Windows ends them with this program, so one closed in the middle leaves nothing writing */
static HANDLE runs_job(void)
{
	const HANDLE job = CreateJobObjectA(NULL, NULL);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;

	if (!job)
		return NULL;
	memset(&limits, 0, sizeof(limits));
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
	return job;
}

/* Started in this program's own current folder (the paths it is given may be relative to it) */
static int start(const maker_run_t *run, process_t *started, HANDLE job)
{
	static char line[COMMAND_SIZE];
	SECURITY_ATTRIBUTES inherited = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
	STARTUPINFOA how;
	PROCESS_INFORMATION process;
	HANDLE output, nothing;
	int good;

	line[0] = '\0';
	for (int argument = 0; run->arguments[argument]; argument++)
		command_argument(line, sizeof(line), run->arguments[argument]);
	if (strlen(line) + 1 >= sizeof(line))    /* (cut: it would write another file, or from others) */
		return 0;
	output = CreateFileA(run->log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &inherited, CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, NULL);
	if (output == INVALID_HANDLE_VALUE)
		return 0;
	nothing = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, NULL);
	memset(&how, 0, sizeof(how));
	how.cb = sizeof(how);
	how.dwFlags = STARTF_USESTDHANDLES;
	how.hStdInput = nothing;
	how.hStdOutput = output;
	how.hStdError = output;
	/* (no window of its own: a window's program has no console, a command line's keeps its own) */
	good = CreateProcessA(run->arguments[0], line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &how, &process) != 0;
	if (good)
	{
		if (job)
			AssignProcessToJobObject(job, process.hProcess);
		CloseHandle(process.hThread);
		*started = process.hProcess;
	}
	CloseHandle(output);
	if (nothing != INVALID_HANDLE_VALUE)
		CloseHandle(nothing);
	return good;
}

/* Waits for one of them to end: its place, with its exit code */
static int wait_one(process_t *running, int count, int *code)
{
	const DWORD which = WaitForMultipleObjects((DWORD)count, running, FALSE, INFINITE);
	const int at = which < WAIT_OBJECT_0 + (DWORD)count ? (int)(which - WAIT_OBJECT_0) : 0;
	DWORD ended = (DWORD)-1;

	if (!GetExitCodeProcess(running[at], &ended))
		ended = (DWORD)-1;
	CloseHandle(running[at]);
	*code = (int)ended;
	return at;
}

static void stop(process_t process)
{
	TerminateProcess(process, 1);
}
#else
static int start(const maker_run_t *run, process_t *started)
{
	posix_spawn_file_actions_t actions;
	int problem;

	if (posix_spawn_file_actions_init(&actions) != 0)
		return 0;
	posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&actions, 1, run->log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_adddup2(&actions, 1, 2);
	problem = posix_spawn(started, run->arguments[0], &actions, NULL, run->arguments, environ);
	posix_spawn_file_actions_destroy(&actions);
	return problem == 0;
}

/* Waits for one of them to end: its place, with its exit code. Any other child that ends meanwhile is left aside */
static int wait_one(process_t *running, int count, int *code)
{
	for (;;)
	{
		int status;
		const pid_t ended = waitpid(-1, &status, 0);

		if (ended < 0 && errno != EINTR)
		{
			*code = -1;
			return 0;
		}
		for (int at = 0; at < count; at++)
			if (running[at] == ended)
			{
				*code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
				return at;
			}
	}
}

static void stop(process_t process)
{
	kill(process, SIGKILL);
}
#endif

int maker_run_all(maker_run_t *runs, int count, int at_once, int (*ended)(void *context, int run), void *context)
{
	process_t running[AT_ONCE_MAX];
	int which[AT_ONCE_MAX], going = 0, next = 0, good = 1;
#ifdef _WIN32
	const HANDLE job = runs_job();
#endif

	if (at_once <= 0)
		at_once = processors();
	if (at_once > AT_ONCE_MAX)
		at_once = AT_ONCE_MAX;
	while (going > 0 || (good && next < count))
	{
		int at, run, code;

		while (good && going < at_once && next < count)
		{
#ifdef _WIN32
			const int started = start(&runs[next], &running[going], job);
#else
			const int started = start(&runs[next], &running[going]);
#endif

			if (started)
				which[going++] = next++;
			else
			{
				runs[next].code = -1;
				good = ended(context, next) != 0;
				next++;
				if (!good)
					for (int other = 0; other < going; other++)
						stop(running[other]);
			}
		}
		if (going == 0)
			continue;
		at = wait_one(running, going, &code);
		run = which[at];
		running[at] = running[--going];
		which[at] = which[going];
		if (!good)
			continue;    /* (stopped with the one that failed) */
		runs[run].code = code;
		good = ended(context, run) != 0;
		if (!good)
			for (int other = 0; other < going; other++)
				stop(running[other]);
	}
#ifdef _WIN32
	if (job)
		CloseHandle(job);
#endif
	return good;
}
