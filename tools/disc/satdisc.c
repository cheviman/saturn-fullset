/**
 *    Name:         satdisc.c
 *    Description:  Portable Sega Saturn disc image builder (ISO 9660 + CUE): the command line. The image is
 *                  satdisc_iso.c's (#70), which the emulator builds in memory too, and so are the audio tracks' files
 *                  and the cue's text (#918), which a game's disc maker compiles in: here, the arguments.
 *    Version:      0.8.1
 *    Created:      17-11-2026
 *    Modified:     28-12-2026 (0.8.1: the arguments are UTF-8 on Windows too, so a path outside the ANSI code page
 *                  works, #1094); 28-12-2026 (0.8.0: cue takes the image and the tracks' names, beside it, #1116); 24-12-2026 (0.7.0: iso --order, #912); 21-12-2026 (0.6.0: track and cue through satdisc_track_file and satdisc_cue_file, #918; the
 *                  cue's paths and names UTF-8 on Windows too); 30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "satdisc_iso.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#define MAX_FILES 4096
#define SATDISC_MAX_PATH 1024

static void die(const char *msg) {
	fprintf(stderr, "satdisc: %s\n", msg);
	exit(1);
}

static void safe_snprintf(char *buf, size_t size, const char *fmt, ...) {
	va_list args;
	va_start(args, fmt);
	int ret = vsnprintf(buf, size, fmt, args);
	va_end(args);
	if (ret < 0 || (size_t)ret >= size) die("path too long");
}

/* The last part of a path, after its last '/' or '\\': the name the cue gives the image. */
static const char *last_name(const char *path) {
	const char *slash = strrchr(path, '/');
	const char *back = strrchr(path, '\\');
	if (back && (!slash || back > slash)) slash = back;
	return slash ? slash + 1 : path;
}

/* Every path here is UTF-8, as satdisc_iso.c takes it. On Windows main's argv is in the ANSI code page, where a
   character outside it has already become '?' (#1094): the arguments are read again from the wide command line. */
#ifdef _WIN32
static char **utf8_arguments(int *argc) {
	wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), argc);
	char **argv = wide ? (char **)calloc((size_t)*argc + 1, sizeof *argv) : NULL;
	if (!argv) die("cannot read the command line");
	for (int i = 0; i < *argc; i++) {
		const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, NULL, 0, NULL, NULL);
		argv[i] = size > 0 ? (char *)malloc((size_t)size) : NULL;
		if (!argv[i] || WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, argv[i], size, NULL, NULL) <= 0)
			die("cannot read the command line");
	}
	LocalFree(wide);
	return argv;	/* they last as long as the program */
}
#endif

/* A file opened for reading by its UTF-8 path: fopen takes the ANSI code page's on Windows. */
static FILE *open_rb(const char *path) {
#ifdef _WIN32
	wchar_t wide[SATDISC_MAX_PATH];
	if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, SATDISC_MAX_PATH) <= 0) die("path too long");
	return _wfopen(wide, L"rb");
#else
	return fopen(path, "rb");
#endif
}

#define CUE_USAGE "satdisc cue <image.iso> [<track.bin>...]\n"
#define ISO_USAGE "satdisc iso [--full-names] [--order <list.txt>] <cd-directory> <IP.BIN> <output-directory> <name>\n"

/* The files' order (#912): a text file, UTF-8, a file of the disc a line, LF or CRLF. The lines stay in the buffer,
   which lasts as long as the program. */
static SatdiscOrder order_read(const char *path) {
	FILE *f = open_rb(path);
	if (!f) die("cannot open the files' order");
	if (fseek(f, 0, SEEK_END) != 0) die("cannot read the files' order");
	long size = ftell(f);
	rewind(f);
	char *text = size >= 0 ? (char *)malloc((size_t)size + 1) : NULL;
	const char **paths = (const char **)malloc(MAX_FILES * sizeof *paths);
	if (!text || !paths) die("out of memory");
	if (fread(text, 1, (size_t)size, f) != (size_t)size) die("cannot read the files' order");
	fclose(f);
	text[size] = 0;
	int count = 0;
	for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
		if (count >= MAX_FILES) die("too many files in the files' order");
		paths[count++] = line;
	}
	SatdiscOrder order = { paths, count };
	return order;
}

int main(int argc, char *argv[]) {
#ifdef _WIN32
	argv = utf8_arguments(&argc);
#endif
	if (argc < 2) {
		fprintf(stderr, "Usage: " ISO_USAGE);
		fprintf(stderr, "       " CUE_USAGE);
		fprintf(stderr, "       satdisc track <audio> <track.bin>\n");
		return 1;
	}

	if (strcmp(argv[1], "track") == 0) {
		if (argc != 4) {
			fprintf(stderr, "Usage: satdisc track <audio> <track.bin>\n");
			return 1;
		}
		char error[SATDISC_ERROR_MAX];
		if (satdisc_track_file(argv[2], argv[3], error, sizeof error) != 0)
			die(error);
		return 0;
	}

	if (strcmp(argv[1], "iso") == 0) {
		/* --full-names (#248): full ISO 9660 names in the primary volume; without it, Level 1 as before. */
		int arg = 2;
		const int full = argc > arg && strcmp(argv[arg], "--full-names") == 0;
		if (full) arg++;
		/* --order (#912): the files' sectors in the order the game reads them. */
		SatdiscOrder order = { NULL, 0 };
		if (argc > arg + 1 && strcmp(argv[arg], "--order") == 0) {
			order = order_read(argv[arg + 1]);
			arg += 2;
		}
		if (argc != arg + 4) {
			fprintf(stderr, "Usage: " ISO_USAGE);
			return 1;
		}
		const char *cd_dir = argv[arg], *ip_path = argv[arg + 1], *out_dir = argv[arg + 2], *name = argv[arg + 3];
		char out_path[SATDISC_MAX_PATH], error[SATDISC_ERROR_MAX];
		safe_snprintf(out_path, sizeof(out_path), "%s/%s.iso", out_dir, name);
		/* Dated SOURCE_DATE_EPOCH when it is set, otherwise now; one that isn't a whole number stops the build (#336). */
		time_t date;
		if (satdisc_iso_date(time(NULL), &date, error, sizeof error) != 0)
			die(error);
		if (satdisc_iso_file_ordered(cd_dir, ip_path, date, full ? SATDISC_NAMES_FULL : SATDISC_NAMES_LEVEL1, &order,
			out_path, error, sizeof error) != 0)
			die(error);
		return 0;

	} else if (strcmp(argv[1], "cue") == 0) {
		/* The tracks by name, in their order: files beside the image, since the cue names them with no folder (#1116). */
		if (argc < 3) {
			fprintf(stderr, "Usage: " CUE_USAGE);
			return 1;
		}
		/* A folder opens on Linux and macOS but isn't read: the arguments of before #1116 began with one. */
		FILE *f_img = open_rb(argv[2]);
		if (!f_img) die("image not found");
		(void)fgetc(f_img);
		if (ferror(f_img)) die("cannot read the image");
		fclose(f_img);

		/* satdisc_cue_file takes the cue's path and writes the names in UTF-8 (#918). */
		const char *image_path = argv[2];
		char cue_path[SATDISC_MAX_PATH];
		const char *base = last_name(image_path);
		size_t len = strlen(image_path);
		if (len >= 4 && strcmp(image_path + len - 4, ".iso") == 0)
			safe_snprintf(cue_path, sizeof cue_path, "%.*s.cue", (int)(len - 4), image_path);
		else
			safe_snprintf(cue_path, sizeof cue_path, "%s.cue", image_path);

		const int count = argc - 3;
		if (count > SATDISC_AUDIO_TRACKS_MAX) die("a disc holds 98 audio tracks at most");
		const char *tracks[SATDISC_AUDIO_TRACKS_MAX];
		const int folder = (int)(last_name(argv[2]) - argv[2]);
		for (int i = 0; i < count; i++) {
			const char *given = argv[3 + i];
			if (last_name(given) != given) die("a track is the name of a file beside the image, not a path");
			char path[SATDISC_MAX_PATH];
			safe_snprintf(path, sizeof path, "%.*s%s", folder, argv[2], given);
			FILE *f_track = open_rb(path);
			if (!f_track) die("a track isn't beside the image");
			fclose(f_track);
			tracks[i] = given;
		}
		char error[SATDISC_ERROR_MAX];
		if (satdisc_cue_file(cue_path, base, tracks, count, error, sizeof error))
			die(error);
		return 0;
	} else {
		fprintf(stderr, "Unknown command: %s\n", argv[1]);
		return 1;
	}
}
