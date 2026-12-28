/**
 *    Name:         maker.c
 *    Description:  The game of the disc maker's test (#1099, tools/tests/disc_maker_test.py): every kind of input and of
 *                  line there is. Its files are the test's, whose sizes and sums it takes from the build (inputs.h).
 *    Version:      0.3.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.3.0: a run that writes nothing, an empty file or a cut one, #1101); 28-12-2026 (0.2.0: prepare's work in runs of its own, #1102)
 *    Author:       Sebastian Toyos
 */

#include "disc_maker.h"
#include "inputs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define wait_seconds(seconds) Sleep((seconds) * 1000)
#else
#include <unistd.h>
#define wait_seconds(seconds) sleep(seconds)
#endif

static const char *const rom_names[] = { "game.zip", "game.rom", NULL };
static const char *const set_names[] = { "set.zip", "set", NULL };
static const char *const music_names[] = { "music.bin", NULL };

static const disc_maker_file_t rom_files[] = { { "game.rom", ROM_SIZE, ROM_CRC } };
static const disc_maker_file_t set_files[] = {
	{ "a.ic1", A_SIZE, A_CRC }, { "b.ic2", B_SIZE, B_CRC }, { "c.ic3", C_SIZE, C_CRC }
};

static const disc_maker_input_t inputs[] = {
	{ .id = "rom", .label = "Game ROM (game.rom, or a .zip with it)", .names = rom_names, .files = rom_files, .file_count = 1,
		.advice_missing = "Put game.rom beside this program, or drop it on this window",
		.advice_wrong = "It is the first version of the game, 5000 bytes" },
	{ .id = "set", .label = "Sound ROMs (set.zip)", .names = set_names, .files = set_files, .file_count = 3,
		.advice_missing = "Put set.zip beside this program", .advice_wrong = "It is the World set's" },
	{ .id = "music", .label = "Music (music.bin)", .names = music_names, .without = "the music" },
};

static unsigned char *read_file(const char *path, size_t *size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *bytes = malloc(1 << 20);

	*size = file && bytes ? fread(bytes, 1, 1 << 20, file) : 0;
	if (file)
		fclose(file);
	return bytes;
}

/* "ready <the set's first file's size>" is nine characters; a run writes each, and a tenth, with the music, is left out
   without it. */
#define PARTS 9
#define ASKED (PARTS + 1)

/* {work}/ready.bin: put together from what the runs of its own wrote, to show that the paths they are given are the ones
   to read, and that each ran. The copy goes first, in a call of its own. */
static const char *prepare(const disc_maker_work_t *work)
{
	static const char *const copy[] = { "copy", "{rom}", "{work}/rom.bin", NULL };
	static const char *const *const first[] = { copy };
	static const char *const music[] = { "part", "9", "{set}", "{work}", "{music}", NULL };
	static char numbers[PARTS][4];
	static const char *lines[PARTS][5];
	static const char *const *asked[ASKED];
	char path[DISC_MAKER_PATH_SIZE + 64], ready[PARTS + 1] = { 0 };
	const char *wrong;
	size_t size;
	FILE *out;

	if ((wrong = disc_maker_run(work, first, 1)) != NULL)
		return wrong;
	snprintf(path, sizeof(path), "%s/rom.bin", work->folder);
	free(read_file(path, &size));
	if (size != ROM_SIZE)
		return "the ROM wasn't copied";
	for (int part = 0; part < PARTS; part++)
	{
		snprintf(numbers[part], sizeof(numbers[part]), "%d", part);
		lines[part][0] = "part";
		lines[part][1] = numbers[part];
		lines[part][2] = "{set}";
		lines[part][3] = "{work}";
		asked[part] = lines[part];
	}
	asked[PARTS] = music;
	if ((wrong = disc_maker_run(work, asked, ASKED)) != NULL)
		return wrong;
	for (int part = 0; part < PARTS; part++)
	{
		unsigned char *bytes;

		snprintf(path, sizeof(path), "%s/part%d.bin", work->folder, part);
		bytes = read_file(path, &size);
		if (size != 1)
		{
			free(bytes);
			return "a part is missing";
		}
		ready[part] = (char)bytes[0];
		free(bytes);
	}
	snprintf(path, sizeof(path), "%s/ready.bin", work->folder);
	if (!(out = fopen(path, "wb")))
		return "ready.bin can't be written";
	fputs(ready, out);
	return fclose(out) == 0 ? NULL : "ready.bin can't be written";
}

/* part <n> <set> <work> [<music>]: the n-th character of ready.bin, into <work>/part<n>.bin. The test slows it, fails it
   and watches for one that goes on after its maker */
static int write_part(int number, const char *set, const char *folder)
{
	const char *const slow = getenv("DISC_MAKER_TEST_PREPARE_SLOW"), *const fail = getenv("DISC_MAKER_TEST_PREPARE_FAIL"),
		*const mark = getenv("DISC_MAKER_TEST_MARK");
	char path[DISC_MAKER_PATH_SIZE + 64], ready[32];
	size_t size;
	FILE *out, *marked;

	snprintf(path, sizeof(path), "%s/a.ic1", set);
	free(read_file(path, &size));
	snprintf(ready, sizeof(ready), "ready %u", (unsigned)size);
	snprintf(path, sizeof(path), "%s/part%d.bin", folder, number);
	if (size != A_SIZE || !(out = fopen(path, "wb")))
		return 1;
	if (number < (int)strlen(ready))
		fputc(ready[number], out);
	fflush(out);
	if (slow)
		wait_seconds(atoi(slow));
	if (slow && mark && (marked = fopen(mark, "ab")) != NULL)
	{
		fprintf(marked, "part %d\n", number);
		fclose(marked);
	}
	if (fail && number == atoi(fail))
	{
		printf("working\npart %d: the test asked it to fail\n", number);
		fclose(out);
		return 3;
	}
	return fclose(out) == 0 ? 0 : 2;
}

/* Whether the environment's variable names the file at 'path' */
static int named(const char *variable, const char *path)
{
	const char *const name = getenv(variable);
	const size_t length = name ? strlen(name) : 0;

	return name && strlen(path) >= length && strcmp(path + strlen(path) - length, name) == 0;
}

/* --key 90, then: xor N <file> | join <folder> | level <text> <rom>; then the file to write. Or prepare's part */
static int write_file(int argc, char **argv)
{
	const char *const out_path = argv[argc - 1], *const slow = getenv("DISC_MAKER_TEST_SLOW"),
		*const mark = getenv("DISC_MAKER_TEST_MARK");
	const unsigned key = argc > 3 ? (unsigned)atoi(argv[2]) : 0;
	FILE *out, *marked;
	size_t size = 0;

	if (argc >= 7 && strcmp(argv[1], "--key") == 0 && strcmp(argv[3], "part") == 0)
		return write_part(atoi(argv[4]), argv[5], argv[6]);
	/* a run that says all went well and left no file, or an empty one */
	if (named("DISC_MAKER_TEST_NOTHING", out_path))
		return 0;
	if (named("DISC_MAKER_TEST_EMPTY", out_path))
		return (out = fopen(out_path, "wb")) != NULL && fclose(out) == 0 ? 0 : 1;
	out = fopen(out_path, "wb");
	if (!out || argc < 6 || strcmp(argv[1], "--key") != 0)
		return 1;
	if (strcmp(argv[3], "xor") == 0)
	{
		unsigned char *const bytes = read_file(argv[5], &size);

		/* (one byte short: a track that isn't whole samples) */
		if (named("DISC_MAKER_TEST_CUT", out_path))
			size--;
		for (size_t at = 0; at < size; at++)
			fputc(bytes[at] ^ key ^ (unsigned)atoi(argv[4]), out);
		free(bytes);
		fflush(out);
		if (slow)
			wait_seconds(atoi(slow));
		/* (it got here: one stopped with its maker doesn't) */
		if (mark && (marked = fopen(mark, "ab")) != NULL)
		{
			fprintf(marked, "%s\n", argv[4]);
			fclose(marked);
		}
		if (getenv("DISC_MAKER_TEST_FAIL") && strcmp(argv[4], getenv("DISC_MAKER_TEST_FAIL")) == 0)
		{
			printf("working\nthe test asked it to fail\n");
			return 3;
		}
	}
	else if (strcmp(argv[3], "join") == 0)
		for (int file = 0; file < 3; file++)
		{
			char path[DISC_MAKER_PATH_SIZE + 64];
			unsigned char *bytes;

			snprintf(path, sizeof(path), "%s/%s", argv[4], set_files[file].name);
			bytes = read_file(path, &size);
			fwrite(bytes, 1, size, out);
			free(bytes);
		}
	else
	{
		unsigned char *const bytes = read_file(argv[4], &size);

		fwrite(bytes, 1, size, out);
		free(bytes);
	}
	return fclose(out) == 0 && size > 0 ? 0 : 2;
}

static const char *const first_options[] = { "--key", "90", NULL };

const disc_maker_game_t disc_maker_game = {
	.title = "Test Saturn", .about = "The Sega Saturn's disc, made of your own ROM", .disc = "TestGame", .programs = "saturn",
	.inputs = inputs, .input_count = 3, .room_mb = 4, .takes = "a moment",
	.prepare = prepare, .prepare_step = "getting the test ready", .first_options = first_options, .write = write_file
};
