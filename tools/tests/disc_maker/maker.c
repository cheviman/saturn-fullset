/**
 *    Name:         maker.c
 *    Description:  The game of the disc maker's test (#1099, tools/tests/disc_maker_test.py): every kind of input and of
 *                  line there is. Its files are the test's, whose sizes and sums it takes from the build (inputs.h).
 *    Version:      0.1.0
 *    Created:      27-12-2026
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

/* {work}/ready.bin: the set's first file's size, to show that the paths it is given are the ones to read */
static const char *prepare(const disc_maker_work_t *work)
{
	char path[DISC_MAKER_PATH_SIZE + 64];
	size_t size;
	FILE *out;

	snprintf(path, sizeof(path), "%s/a.ic1", work->paths[1]);
	free(read_file(path, &size));
	snprintf(path, sizeof(path), "%s/ready.bin", work->folder);
	if (size != A_SIZE || !(out = fopen(path, "wb")))
		return "a.ic1 can't be read";
	fprintf(out, "ready %u", (unsigned)size);
	return fclose(out) == 0 ? NULL : "ready.bin can't be written";
}

/* --key 90, then: xor N <file> | join <folder> | level <text> <rom>; then the file to write */
static int write_file(int argc, char **argv)
{
	const char *const out_path = argv[argc - 1], *const slow = getenv("DISC_MAKER_TEST_SLOW"),
		*const mark = getenv("DISC_MAKER_TEST_MARK");
	const unsigned key = argc > 3 ? (unsigned)atoi(argv[2]) : 0;
	FILE *out = fopen(out_path, "wb"), *marked;
	size_t size = 0;

	if (!out || argc < 6 || strcmp(argv[1], "--key") != 0)
		return 1;
	if (strcmp(argv[3], "xor") == 0)
	{
		unsigned char *const bytes = read_file(argv[5], &size);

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
