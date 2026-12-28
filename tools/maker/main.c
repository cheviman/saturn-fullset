/**
 *    Name:         main.c
 *    Description:  A game's disc maker (#1099): the program a player runs to make the game's disc on their computer.
 *    Version:      0.1.1
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.1.1: a run whose maker is gone before it starts ends too, #1102)
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners Saturn's maker (ports/saturn/maker/main.c), whose author gives it here under this repository's MIT
 *    licence.
 *
 *    Started with nothing (a double click) it opens its window (window.c); with a file dropped on it, or where there is
 *    no window to show, it makes the disc at once in its console, which waits for Enter at the end. With options it is a
 *    console program and nothing else; --help says them. Started with --write first it writes one of the disc's files
 *    and ends: run.c starts it so, and the game's own build may too.
 */

#include "maker.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef __linux__
#include <signal.h>
#include <sys/prctl.h>
#elif defined(__APPLE__)
#include <pthread.h>
#include <sys/event.h>
#endif

static int waits;    /* started without options (a double click, a file dropped on it): it waits for Enter */

static int finish(int code)
{
	if (waits)
	{
		printf("\nPress Enter to close.\n");
		(void)getchar();
	}
	return code;
}

/* To 'output': the console for who asks with --help, the errors for an option that isn't one */
static int usage(FILE *output, int code)
{
	fprintf(output, "Usage: %s [options]\n", disc_maker_game.title);
	for (int input = 0; input < disc_maker_game.input_count; input++)
		fprintf(output, "  --%-10s %s\n", disc_maker_game.inputs[input].id, disc_maker_game.inputs[input].label);
	fprintf(output, "  --%-10s the game's programs (by default the folder %s beside this program)\n", disc_maker_game.programs,
		disc_maker_game.programs);
	fprintf(output, "  --%-10s the folder %s goes in, with %s.cue and %s.iso: your drive emulator's card,\n"
		"               or any (by default beside this program)\n", "out", disc_maker_game.disc, disc_maker_game.disc,
		disc_maker_game.disc);
	return code;
}

#ifdef __APPLE__
/* Waits for the maker that started this one to end, and ends with it */
static void *end_with_maker(void *unused)
{
	const int queue = kqueue();
	struct kevent wanted, ended;

	(void)unused;
	EV_SET(&wanted, getppid(), EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
	if (queue >= 0 && kevent(queue, &wanted, 1, &ended, 1, NULL) == 1 && !(ended.flags & EV_ERROR))
		_exit(1);
	return NULL;
}
#endif

/* One of the disc's files: argv[1] is --write, and the path to write is the last */
static int write_file(int argc, char **argv)
{
	/* One left behind by a maker that was stopped would go on writing, in the way of the next. (On Windows run.c's job
	   ends it.) */
#ifdef __linux__
	prctl(PR_SET_PDEATHSIG, SIGKILL);
#elif defined(__APPLE__)
	pthread_t watch;

	if (pthread_create(&watch, NULL, end_with_maker, NULL) == 0)
		pthread_detach(watch);
#endif
#ifndef _WIN32
	/* The maker may have been stopped before the lines above: nothing would tell of it then. (Without the variable the
	   game's own build started this one.) */
	const char *const parent = getenv(MAKER_PARENT_VARIABLE);

	if (parent && strtol(parent, NULL, 10) != (long)getppid())
	{
		fprintf(stderr, "the disc maker that started this run is gone\n");
		return 1;
	}
#endif
	if (argc == 5 && strcmp(argv[2], MAKER_COPY) == 0)
	{
		if (maker_copy_file(argv[3], argv[4]))
			return 0;
		fprintf(stderr, "%s can't be copied\n", argv[3]);
		return 1;
	}
	if (!disc_maker_game.write)
	{
		fprintf(stderr, "this program writes no file of its own\n");
		return 1;
	}
	argv[1] = argv[0];
	return disc_maker_game.write(argc - 1, argv + 1);
}

/* Where an option's value goes, or NULL when there is no such option */
static char *option(maker_inputs_t *inputs, const char *name)
{
	if (strncmp(name, "--", 2) != 0)
		return NULL;
	name += 2;
	for (int input = 0; input < disc_maker_game.input_count; input++)
		if (strcmp(name, disc_maker_game.inputs[input].id) == 0)
			return inputs->input[input];
	if (strcmp(name, disc_maker_game.programs) == 0)
		return inputs->programs;
	return strcmp(name, "out") == 0 ? inputs->out : NULL;
}

/* A path given to the maker, or false when it is longer than it can hold (cut, it would name another file) */
static int take_path(char *target, const char *path)
{
	if (snprintf(target, DISC_MAKER_PATH_SIZE, "%s", path) < DISC_MAKER_PATH_SIZE)
		return 1;
	fprintf(stderr, "This path is too long: %s\n", path);
	return 0;
}

int main(int argc, char **argv)
{
	static maker_inputs_t inputs;
	static maker_outcome_t outcome;
	char here[DISC_MAKER_PATH_SIZE], next[256];

	if (argc > 1 && strcmp(argv[1], MAKER_WRITE_OPTION) == 0)
		return write_file(argc, argv);
#ifndef _WIN32
	/* (here, while the program has one thread: the window's work runs in another) */
	snprintf(next, sizeof(next), "%ld", (long)getpid());
	setenv(MAKER_PARENT_VARIABLE, next, 1);
#endif
	waits = 1;
	maker_own_folder(here, sizeof(here));
#ifdef DISC_MAKER_WINDOW
	if (argc < 2)
	{
		const int code = maker_window(here);

		if (code >= 0)
			return code;
	}
#endif
	for (int at = 1; at < argc; at++)
	{
		char *target;

		if (argv[at][0] != '-')
		{
			if (!take_path(inputs.input[maker_dropped(argv[at])], argv[at]))
				return finish(2);
			continue;
		}
		waits = 0;    /* (a command line: the window is someone's console) */
		if (strcmp(argv[at], "--help") == 0)
			return usage(stdout, 0);
		target = option(&inputs, argv[at]);
		if (!target || at + 1 >= argc)
			return usage(stderr, 2);
		if (!take_path(target, argv[++at]))
			return 2;
	}
	printf("%s: %s\n\n", disc_maker_game.title, disc_maker_game.about);
	maker_defaults(&inputs, here);
	if (!maker_make_disc(&inputs, stdout, NULL, NULL, &outcome))
	{
		fflush(stdout);
		fprintf(stderr, "\n%s%s%s\n", outcome.what, outcome.detail[0] ? ": " : "", outcome.detail);
		if (outcome.advice[0])
			fprintf(stderr, "%s\n", outcome.advice);
		return finish(1);
	}
	maker_next(next, sizeof(next));
	printf("\n%s,\nor burn %s.cue to a CD-R.\n", next, disc_maker_game.disc);
	return finish(0);
}
