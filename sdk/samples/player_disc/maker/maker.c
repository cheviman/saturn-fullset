/**
 *    Name:         maker.c
 *    Description:  What the player_disc sample's disc maker is (#1099): the files it asks the player for, and what turns
 *                  them into the disc's. The window, the .zip files, the image and the rest are Janus's (disc_maker.h).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 */

#include "disc_maker.h"

#include <stdio.h>
#include <string.h>

/* tower.rom (make_rom.py): its tiles' letters, and their dots in two planes */
#define ROM_SIZE	128
#define ROM_TILES	8
#define ROM_LETTERS	9
#define ROM_DOTS	64
#define TILE_BYTES	16
#define TILE_ROWS	8

static const char *const rom_names[] = { "tower.zip", "tower.rom", NULL };
static const char *const colour_names[] = { "tower.pal", NULL };
static const disc_maker_file_t rom_files[] = { { "tower.rom", ROM_SIZE, 0xb208a352 } };
static const disc_maker_file_t colour_files[] = { { "tower.pal", 32, 0x55b96d83 } };

static const disc_maker_input_t inputs[] = {
	{
		.id = "rom",
		.label = "Tower's ROM (tower.rom, or a .zip with it)",
		.names = rom_names,
		.files = rom_files,
		.file_count = 1,
		.advice_missing = "Put tower.rom beside this program, or drop it on this window",
		.advice_wrong = "It is the only version there is: make_rom.py writes it"
	},
	{
		.id = "colours",
		.label = "Its colours (tower.pal)",
		.names = colour_names,
		.files = colour_files,
		.file_count = 1,
		.without = "the original's colours",
		.advice_wrong = "Take it away to make the disc without it"
	}
};

static int failed(const char *what)
{
	printf("%s\n", what);
	return 1;
}

/* A row's 8 dots of two planes as 4 bytes, 4 bits a dot, the way the VDP2 reads a 16-colour cell */
static void row_write(unsigned char low, unsigned char high, FILE *out)
{
	for (int dot = 0; dot < 8; dot += 2)
	{
		const int left = (low >> (7 - dot) & 1) | (high >> (7 - dot) & 1) << 1;
		const int right = (low >> (6 - dot) & 1) | (high >> (6 - dot) & 1) << 1;

		fputc(left << 4 | right, out);
	}
}

static void tiles_write(const unsigned char *rom, FILE *out)
{
	for (int tile = 0; tile < rom[ROM_TILES]; tile++)
	{
		const unsigned char *const dots = rom + ROM_DOTS + tile * TILE_BYTES;

		for (int row = 0; row < TILE_ROWS; row++)
			row_write(dots[row], dots[TILE_ROWS + row], out);
	}
}

/* Each letter of the level as the tile it is in the ROM: a map's cell, 32 bits, big endian (scroll_plane.h) */
static int map_write(const unsigned char *rom, FILE *level, FILE *out)
{
	int letter;

	while ((letter = fgetc(level)) != EOF)
	{
		const void *const found = memchr(rom + ROM_LETTERS, letter, rom[ROM_TILES]);

		if (letter == '\n' || letter == '\r')
			continue;
		if (!found)
			return 0;
		fputc(0, out);
		fputc(0, out);
		fputc(0, out);
		fputc((int)((const unsigned char *)found - (rom + ROM_LETTERS)), out);
	}
	return 1;
}

/* tiles <rom> <out>, or map <rom> <level> <out>: player_files.txt's lines */
static int write_file(int argc, char **argv)
{
	unsigned char rom[ROM_SIZE];
	FILE *in, *out, *level;
	int good = 1;

	if (argc < 4 || !(in = fopen(argv[2], "rb")))
		return failed("the ROM can't be read");
	good = fread(rom, 1, sizeof(rom), in) == sizeof(rom);
	fclose(in);
	if (!good)
		return failed("the ROM is cut");
	if (!(out = fopen(argv[argc - 1], "wb")))
		return failed("it can't be written");
	if (strcmp(argv[1], "tiles") == 0)
		tiles_write(rom, out);
	else if (strcmp(argv[1], "map") == 0 && argc == 5 && (level = fopen(argv[3], "rb")) != NULL)
	{
		good = map_write(rom, level, out);
		fclose(level);
	}
	else
		good = 0;
	if (fclose(out) != 0 || !good)
		return failed("its data isn't what it should be");
	return 0;
}

const disc_maker_game_t disc_maker_game = {
	.title = "Tower Saturn",
	.about = "The Sega Saturn's disc, made of your own ROM",
	.disc = "Tower",
	.programs = "saturn",
	.inputs = inputs,
	.input_count = sizeof(inputs) / sizeof(inputs[0]),
	.room_mb = 8,
	.takes = "a moment",
	.write = write_file
};
