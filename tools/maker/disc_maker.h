/**
 *    Name:         disc_maker.h
 *    Description:  A game's disc maker (#1099): the program the player runs on their computer to finish a disc that can't
 *                  ship whole, since part of it comes from files of the player's own (a ROM). The window, the console,
 *                  the checks and the disc's image are Janus's; a game declares here its names, the files it asks for
 *                  and what writes each of the disc's files.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: disc_maker_run, #1102)
 *    Author:       Sebastian Toyos
 *
 *    A game's maker is a C file with one disc_maker_game and its write function, and the list of the disc's files that
 *    come from the player's (disc_maker.cmake). Taken from OutRunners Saturn's maker (ports/saturn/maker).
 *    Paths are as the C library's fopen takes them: on Windows, in the system's code page.
 */

#ifndef DISC_MAKER_H
#define DISC_MAKER_H

#include <stddef.h>
#include <stdint.h>

/* The longest path the maker holds, its end included. */
#define DISC_MAKER_PATH_SIZE 1100
/* The most inputs a game asks the player for. */
#define DISC_MAKER_INPUTS_MAX 6

/* A file the player has to bring, known by its size and its CRC-32 (the one a .zip and MAME's lists give). */
typedef struct disc_maker_file {
	const char *name;    /* its name in a folder, and in the messages; in a .zip it may have any */
	uint32_t size;
	uint32_t crc32;
} disc_maker_file_t;

/* Something the player brings: one file, or a set of them. */
typedef struct disc_maker_input {
	const char *id;                    /* "rom": the option --rom, and {rom} in the list */
	const char *label;                 /* its row in the window: "ROM set (tower.zip: MAME's, World)" */
	const char *const *names;          /* the files or folders looked for beside the maker, in order; ends with NULL */
	/* What it has to be. One file: that file as it is, or inside a .zip under any name. Several: all of them, in a .zip
	   or in a folder. None (0): whatever `check` takes, or any file. */
	const disc_maker_file_t *files;
	int file_count;
	/* The game's own look at the path the player gave, in place of `files`: NULL when it is good, or what is wrong. It
	   runs when the disc is made, not while the window waits. */
	const char *(*check)(const char *path);
	/* NULL for one the disc can't be made without. Otherwise what the disc has none of when it isn't there ("the
	   music"): the list's lines that name it are left out, and the window says so. */
	const char *without;
	const char *advice_missing;        /* what to do when it isn't there: "Put tower.rom beside this program" */
	const char *advice_wrong;          /* what to do when it is another: "It is the World version, revision 1" */
} disc_maker_input_t;

/* What `prepare` is given. */
typedef struct disc_maker_work {
	const char *folder;                /* the work folder, {work} in the list; it goes at the end, made or not */
	const char *const *paths;          /* each input's, in the game's order; NULL for an optional one that isn't there */
} disc_maker_work_t;

/* What a game declares: the maker's sources ask for one with this name, disc_maker_game. */
typedef struct disc_maker_game {
	const char *title;                 /* the program's name: "Tower Saturn" */
	const char *about;                 /* the line under it: "The Sega Saturn's disc, made of your own ROM set" */
	const char *disc;                  /* the folder made, with <disc>.cue and <disc>.iso in it: "Tower" */
	const char *programs;              /* the kit's folder beside the maker, and its option: "saturn" */
	const disc_maker_input_t *inputs;
	int input_count;
	unsigned room_mb;                  /* what making it takes at its most: the disc's folder, its image, the work */
	const char *takes;                 /* how long it takes, for the window: "a few minutes"; NULL for nothing */
	/* How many of the disc's files are written at a time, each in a process of its own; 0 for one a processor. */
	int at_once;
	/* What the list's files are all made of, done once before them; NULL for nothing. It returns NULL, or what failed. */
	const char *(*prepare)(const disc_maker_work_t *work);
	const char *prepare_step;          /* what it is doing, for the window: "taking the assets out of the ROM set" */
	/* Options put before each line's in every run, ending with NULL; {work} and {<id>} stand in them too. */
	const char *const *first_options;
	/* Writes one of the disc's files, in a process of its own: argv[0] the program, then first_options, the line's
	   options and the path to write. 0 when it is written; what it prints last is what the player is told when it isn't.
	   NULL when every line is a `copy`. */
	int (*write)(int argc, char **argv);
	const char *next;                  /* what to do with the disc; NULL for a drive emulator's card and a CD-R */
} disc_maker_game_t;

extern const disc_maker_game_t disc_maker_game;

/* From prepare: this program again for each of the 'count' options, with --write and those options, at_once at a time,
   for what has to be done in processes of its own before the list's files. options[i] ends with NULL and is as a line's
   of the list: first_options go before it (not before a `copy`), {work} and {<id>} are put in place, and one that names
   an optional input that isn't there is left out. No path to write is added: the options say where each run writes, in
   work->folder. `write` gets them as it gets a line's. NULL when all ended well (their exit code 0), else the last line
   the one that failed printed, good until the next call, and the others are stopped. Their lines go to the log, the
   window counts them under prepare_step, and they end with the maker when it is stopped. Call it from prepare's own
   thread, one call at a time; a next call starts after the last has ended, so a step the others need goes first in a
   call of its own. */
const char *disc_maker_run(const disc_maker_work_t *work, const char *const *const *options, int count);

#endif
