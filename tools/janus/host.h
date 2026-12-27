/**
 *    Name:         host.h
 *    Description:  What the SDK's command line asks of the operating system: files and folders by UTF-8 paths, the
 *                  folder Janus is installed in, and a program run as a child (#43). Used by janus.c, update.c,
 *                  project.c and launcher.c.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     27-12-2026 (0.2.0: write_new_file, path_within, #900), 24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_HOST_H
#define JANUS_HOST_H

#include <stddef.h>
#include <stdio.h>

#ifdef _WIN32
#define PROGRAM_SUFFIX ".exe"
#else
#define PROGRAM_SUFFIX ""
#endif

/* Text and paths. What they return is malloc'd; NULL when there is no memory. */
char *str_dup(const char *s);
char *str_join(const char *a, const char *b);	/* a/b */
void strip_trailing_sep(char *s);
char *last_component(const char *path);
int is_absolute(const char *p);

/* Files and folders. A path of 248 characters or more works on Windows too, when it is absolute. */
int path_is_dir(const char *path);
int path_exists(const char *path);
int make_dir(const char *path);
FILE *open_rb(const char *path);
FILE *open_wb(const char *path);
void remove_file(const char *path);
int file_mtime(const char *path, unsigned long long *t);
unsigned char *read_file(const char *path, size_t *out_size);	/* with a 0 after its last byte */
int copy_file(const char *from, const char *to);
typedef int (*dir_cb)(const char *name, int is_dir, void *user);
int list_dir(const char *path, dir_cb cb, void *user);

/* What a path is, a link itself and not what it points at: 'f' a file, 'd' a folder, 'l' a link (on Windows, any
   reparse point), '?' something else, 0 nothing. */
int path_type(const char *path);
/* 1 when the owner can run it; on Windows, always. */
int is_executable(const char *path);
int make_executable(const char *path);
/* Writes a small file so that a reader finds the old text or the new, never a part: a file beside it, then renamed
   over it. 0, or -1 with the old file as it was. */
int write_file_whole(const char *path, const void *data, size_t size);
/* A new file, never one that is there nor through a link: 0, 1 when something has that name, -1 when it can't be
   written, and then nothing is left. */
int write_new_file(const char *path, const void *data, size_t size);
/* The path of a file inside folder, for a path given by somebody who isn't trusted (an agent, #900): relative to folder,
   or absolute and under it. malloc'd; NULL with the reason in why, for one that leaves the folder, one with "..", a link on
   the way or at its end, a network or device path, and a name Windows reads as something else (a device's, a file's stream,
   one that ends in a dot or a space), the same on every platform. The file itself may not be there; its folder must be. */
char *path_within(const char *folder, const char *path, const char **why);
/* Renames <from> over <to>, a file: at every moment <to> is one of the two. */
int replace_file(const char *from, const char *to);
/* Renames a folder; <to> must not be there. Windows refuses while another program (an antivirus) holds a file of it
   open, so it is tried again for some seconds. */
int rename_folder(const char *from, const char *to);
/* Deletes a file or a folder with all it holds; a link is deleted, not followed. 0 when nothing is left. */
int remove_tree(const char *path);
/* Waits for a written file to be on the disk. For many: write_out each, which only sends it, and then flush_all with
   the last one, which waits for them all. */
void flush_file(const char *path);
void write_out(const char *path);
void flush_all(const char *last);
/* The path from the root, with '/'; on POSIX with its links resolved too, and NULL when nothing is there. */
char *absolute_path(const char *path);
/* A text file of at most <limit> bytes, whole, with a 0 after it; NULL when it can't be read or is longer. */
char *read_text(const char *path, size_t limit, size_t *out_size);

/* An exclusive lock on a file, held until the process ends and, on POSIX, until the programs it started end too. 0;
   1 when another process has it; -1 when the file can't be made. */
int lock_file(const char *path);

/* Janus's own place. */
char *get_exe_path(void);
char *get_root(void);	/* the folder above the program's, with '/' */
/* The program on PATH, or NULL. */
char *find_program(const char *name);

/* How a child ended. A crash is not "did not start": on Windows a crashed process's exit code is the NTSTATUS that
   stopped it (0xC0000005, an access violation), which as an int is negative and used to read as a process never
   created (#888); on POSIX it is a signal. */
typedef struct {
	int started;		/* 0: the process was never created (or exec failed) */
	int crashed;		/* 1: it was stopped, not exited: code is the NTSTATUS (Windows) or the signal (POSIX) */
	unsigned long code;	/* its exit code when it exited */
} child_end;

void crash_text(const child_end *e, char *buf, size_t size);
/* argv[0] with argv; its exit code, or -1 (end says why). */
int run_process(char *const *argv, child_end *end);
/* The same on janus's own standard input, output and error; on POSIX it takes janus's place and doesn't return. */
int run_attached(char *const *argv, child_end *end);
/* The same with its standard output in a file (NULL: nowhere), and ended when janus ends. */
int run_to_file(char *const *argv, const char *out, child_end *end);
void set_env(const char *name, const char *value);

/* The command line in UTF-8: on Windows argv from the CRT is in the ANSI code page, and non-ASCII becomes '?'. NULL
   when it can't be read. free_arguments frees it. */
char **utf8_arguments(int c_argc, char **c_argv, int *argc);
void free_arguments(int argc, char **argv);

#endif
