/**
 *    Name:         maker.h
 *    Description:  What the disc maker's own sources share (#1099); a game includes disc_maker.h alone.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: packed files and audio tracks of the player's, #1101)
 *    Author:       Sebastian Toyos
 */

#ifndef MAKER_H
#define MAKER_H

#include "disc_maker.h"

#include <stdio.h>

/* Room for a path of the work folder's, longer than the ones the player gives. */
#define MAKER_WORK_PATH_SIZE (DISC_MAKER_PATH_SIZE + 160)
/* The first argument of the maker's own runs, one for each of the disc's files. */
#define MAKER_WRITE_OPTION "--write"
/* The maker's process number, in its runs' environment: a run whose parent isn't it any more was left behind. */
#define MAKER_PARENT_VARIABLE "DISC_MAKER_PARENT"
/* The first option of a line of the list whose file is one of the player's as it is. */
#define MAKER_COPY "copy"

/* ---- files.c: paths, files and folders ---- */

int maker_file_exists(const char *path);
int maker_folder_exists(const char *path);
/* 'folder' and 'name' as one path. False when it doesn't fit (cut there). */
int maker_join(const char *folder, const char *name, char *path, size_t size);
unsigned long long maker_file_size(const char *path);
/* When it was last written, 0 when it isn't there. */
long long maker_file_time(const char *path);
/* A path in UTF-8 as fopen takes it: on Windows in the system's code page, by its short name where its own has letters
   the code page hasn't. False where it has none either: nothing here can open it. */
int maker_native_path(const char *utf8, char *path, size_t size);
/* The other way, for satdisc_iso.c. */
int maker_utf8_path(const char *path, char *utf8, size_t size);
int maker_copy_file(const char *from, const char *to);
int maker_write_bytes(const char *path, const void *bytes, size_t size);
/* The folder there, made with those it is in where they aren't. */
int maker_make_folders(const char *path);
int maker_make_folder(const char *path);
/* True when a file can be written at 'path', where there may be one already: false for one another program has open. */
int maker_replaceable(const char *path);
/* 'from' at 'to', in place of the file that may be there, which stays when it can't be done. */
int maker_replace(const char *from, const char *to);
/* The bytes free in 'folder': false when the system doesn't say. */
int maker_room(const char *folder, unsigned long long *room);
/* The folder and everything in it, gone: true when it isn't there. A link is removed, not what it points at. */
int maker_remove_tree(const char *path);
/* The folder 'from' into 'to' (made). What failed in 'failed'. */
int maker_copy_tree(const char *from, const char *to, char *failed, size_t size);
/* The maker's own program: false when the system doesn't tell, or its name can't be opened. */
int maker_self(char *path, size_t size);
/* Its folder, with its separator; "" when the system doesn't tell. */
void maker_own_folder(char *folder, size_t size);

/* ---- zip.c: a .zip's files, known by their CRC-32 ---- */

typedef struct maker_zip_entry {
	uint32_t method, packed, size, crc32, local;
} maker_zip_entry_t;

uint32_t maker_crc32(uint32_t crc, const void *data, size_t size);
/* True when the file is a .zip whose directory can be read. */
int maker_zip_is(FILE *zip);
/* The entry with that CRC-32 and size, whatever its name: false when there is none. */
int maker_zip_find(FILE *zip, uint32_t crc32, uint32_t size, maker_zip_entry_t *entry);
/* An entry's bytes, unpacked and checked against its CRC-32 (the caller frees them); NULL when they aren't it. */
unsigned char *maker_zip_read(FILE *zip, const maker_zip_entry_t *entry);

/* ---- input.c: what the player brings ---- */

typedef struct maker_inputs {
	char input[DISC_MAKER_INPUTS_MAX][DISC_MAKER_PATH_SIZE];
	char programs[DISC_MAKER_PATH_SIZE];
	char out[DISC_MAKER_PATH_SIZE];     /* the folder the disc's goes in */
} maker_inputs_t;

typedef enum maker_state {
	MAKER_FOUND,
	MAKER_MISSING,
	MAKER_WRONG
} maker_state_t;

/* The inputs that weren't given, beside the maker (in the folder 'here', with its separator). */
void maker_defaults(maker_inputs_t *inputs, const char *here);
/* The input a file dropped on the maker is: the one it is good for, else the one with its name, else the first. */
int maker_dropped(const char *path);
/* What an input's path is. 'detail' says what is wrong. The last answer for each input is kept while the file's size and
   time stay the same, since the window asks each time it comes to the front. */
maker_state_t maker_input_state(int input, const char *path, char *detail, size_t size);
/* The path the list's {<id>} stands for: the player's own, or the files taken out of the .zip into 'folder' (there
   already). False with what failed in 'ready'. */
int maker_input_ready(int input, const char *path, const char *folder, char *ready, size_t size);
/* What the kit's folder is: 'detail' says what is wrong with it, one of another version than the maker's list too.
   Every file it lists has to be there with its size; with 'contents', which reads them all, its CRC-32 too (#1103). */
maker_state_t maker_programs_state(const char *programs, int contents, char *detail, size_t size);
/* The name in the kit's audio/ of the player's track that the list calls 'name' ("player audio/<file> <name>"): false
   when the kit has no such line, or it doesn't fit. */
int maker_kit_track(const char *programs, const char *name, char *file, size_t size);

/* ---- run.c: the maker started again, for each of the disc's files ---- */

typedef struct maker_run {
	char *const *arguments;             /* the program first, NULL last */
	const char *log;                    /* the file its output goes to */
	int code;                           /* its exit code; -1 when it couldn't start or didn't end by itself */
} maker_run_t;

/* Runs them, 'at_once' at a time (0: one a processor), and calls 'ended' as each ends. It stops at the first 'ended' that
   returns false, with the others stopped; true when all ended well. */
int maker_run_all(maker_run_t *runs, int count, int at_once, int (*ended)(void *context, int run), void *context);

/* ---- make_disc.c: the disc ---- */

typedef struct maker_outcome {
	char what[128];                                  /* what failed */
	char detail[DISC_MAKER_PATH_SIZE + 128];         /* what it failed on, or "" */
	char advice[128];                                /* what the player can do about it, or "" */
	unsigned long long size;                         /* the image's bytes, once it is written */
	char cue[MAKER_WORK_PATH_SIZE];
} maker_outcome_t;

/* Told what the maker is at: 'done' of 'total' files, or 0 of 0 while there is nothing to count. 'step' is the caller's
   to copy. */
typedef void (*maker_step_t)(void *context, const char *step, int done, int total);

/* The disc in inputs->out: true when it is written. Each step's lines go to 'log' unless it is NULL. */
int maker_make_disc(const maker_inputs_t *inputs, FILE *log, maker_step_t step, void *context, maker_outcome_t *outcome);
/* What to do with the disc once it is made. */
void maker_next(char *text, size_t size);

/* ---- window.c ---- */

/* The window until it is closed: its exit code, or -1 when the computer has none to show, and the caller goes on in its
   console. 'here' is the maker's folder, "" when its name can't be used. */
int maker_window(const char *here);

/* ---- the list, written by disc_maker.cmake from the game's ---- */

typedef struct maker_option {
	const char *text;
	int file;                           /* the maker_list_inputs[] it is the name of, or -1 */
} maker_option_t;

/* What a line's file is (player_files.cmake: "packed" and "track" before its options). */
typedef enum maker_kind {
	MAKER_FILE = 0,          /* on the disc as it is written */
	MAKER_PACKED_FILE,       /* packed for fs_load() once written, as the build's COMPRESSED (#1101) */
	MAKER_TRACK_FILE         /* an audio track's source, the player's (PLAYER_TRACKS, #1101) */
} maker_kind_t;

typedef struct maker_list_file {
	const char *name;
	int option_count;
	const maker_option_t *options;
	maker_kind_t kind;
} maker_list_file_t;

typedef struct maker_list_input {
	const char *path;
	size_t size;
	const unsigned char *bytes;
} maker_list_input_t;

extern const maker_list_file_t maker_list_files[];
extern const int maker_list_file_count;
extern const maker_list_input_t maker_list_inputs[];    /* the project's files the options name, carried whole */
extern const int maker_list_input_count;
extern const unsigned char maker_font[];                /* the window's letters, font.bmp */
extern const size_t maker_font_size;

#endif
