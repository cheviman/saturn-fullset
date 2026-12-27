/**
 *    Name:         input.c
 *    Description:  What the player brings to the disc maker (#1099): where each file is looked for, whether it is the
 *                  one the game asks for, and the files taken out of a .zip.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 */

#include "maker.h"
#include "satdisc_iso.h"

#include <stdlib.h>
#include <string.h>

/* The program the IP.BIN's loader reads, and the kit's disc folder (saturn_add_disc's names). */
#define FIRST_READ "A.BIN"
#define KIT_TREE "cd"
/* The kit's line that names one of the player's files (satdisc_iso.h, "A disc's kit"). */
#define KIT_PLAYER "player "
#define READ_BLOCK 65536

/* ---- where they are ---- */

void maker_defaults(maker_inputs_t *inputs, const char *here)
{
	for (int input = 0; input < disc_maker_game.input_count; input++)
	{
		const char *const *const names = disc_maker_game.inputs[input].names;
		char *const path = inputs->input[input];

		if (path[0])
			continue;
		for (int name = 0; names && names[name]; name++)
		{
			char probe[DISC_MAKER_PATH_SIZE];

			if (snprintf(probe, sizeof(probe), "%s%s", here, names[name]) >= (int)sizeof(probe))
				continue;
			/* (the first name when none is there: the messages say it) */
			if (name == 0 || maker_file_exists(probe) || maker_folder_exists(probe))
				memcpy(path, probe, sizeof(probe));
			if (maker_file_exists(probe) || maker_folder_exists(probe))
				break;
		}
	}
	if (!inputs->programs[0])
		snprintf(inputs->programs, sizeof(inputs->programs), "%s%s", here, disc_maker_game.programs);
	if (!inputs->out[0])
		snprintf(inputs->out, sizeof(inputs->out), "%s", here);
}

static const char *name_of(const char *path)
{
	const char *name = path;

	for (; *path; path++)
		if (*path == '/' || *path == '\\')
			name = path + 1;
	return name;
}

int maker_dropped(const char *path)
{
	char detail[256];

	for (int input = 0; input < disc_maker_game.input_count; input++)
		if (disc_maker_game.inputs[input].file_count > 0
			&& maker_input_state(input, path, detail, sizeof(detail)) == MAKER_FOUND)
			return input;
	for (int input = 0; input < disc_maker_game.input_count; input++)
	{
		const char *const *const names = disc_maker_game.inputs[input].names;

		for (int name = 0; names && names[name]; name++)
			if (strcmp(name_of(path), names[name]) == 0)
				return input;
	}
	return 0;
}

/* ---- what they are ---- */

static int file_is(const char *path, const disc_maker_file_t *file)
{
	static unsigned char block[READ_BLOCK];
	uint32_t crc = 0;
	size_t got;
	FILE *input;

	/* (its size first: a file of gigabytes dropped by mistake isn't read) */
	if (maker_file_size(path) != file->size || !(input = fopen(path, "rb")))
		return 0;
	while ((got = fread(block, 1, sizeof(block), input)) > 0)
		crc = maker_crc32(crc, block, got);
	fclose(input);
	return crc == file->crc32;
}

/* The path of 'file' in the folder 'folder', and whether it is the one asked for */
static int folder_has(const char *folder, const disc_maker_file_t *file, char *path, size_t size)
{
	return maker_join(folder, file->name, path, size) && file_is(path, file);
}

static maker_state_t look(const disc_maker_input_t *input, const char *path, char *detail, size_t size)
{
	const char *first = NULL;
	int wanting = 0;
	FILE *zip = NULL;

	if (maker_folder_exists(path))
	{
		char inside[MAKER_WORK_PATH_SIZE];

		for (int file = 0; file < input->file_count; file++)
			if (!folder_has(path, &input->files[file], inside, sizeof(inside)) && wanting++ == 0)
				first = input->files[file].name;
	}
	else
	{
		if (input->file_count == 1 && file_is(path, &input->files[0]))
			return MAKER_FOUND;
		if (!(zip = fopen(path, "rb")) || !maker_zip_is(zip))
		{
			if (zip)
				fclose(zip);
			if (input->file_count > 1)
				snprintf(detail, size, "not a .zip, nor a folder");
			else
				snprintf(detail, size, "not %s, or not whole", input->files[0].name);
			return MAKER_WRONG;
		}
		for (int file = 0; file < input->file_count; file++)
		{
			maker_zip_entry_t entry;

			if (!maker_zip_find(zip, input->files[file].crc32, input->files[file].size, &entry) && wanting++ == 0)
				first = input->files[file].name;
		}
		fclose(zip);
	}
	if (!wanting)
		return MAKER_FOUND;
	if (wanting == 1)
		snprintf(detail, size, "%s is missing, or another version", first);
	else
		snprintf(detail, size, "%s and %d more are missing, or another version", first, wanting - 1);
	return MAKER_WRONG;
}

/* What tells whether the files at 'path' are the ones looked at before, without reading them */
static unsigned long long mark_of(const disc_maker_input_t *input, const char *path)
{
	unsigned long long mark = maker_file_size(path) * 31 + (unsigned long long)maker_file_time(path);

	if (maker_folder_exists(path))
		for (int file = 0; file < input->file_count; file++)
		{
			char inside[MAKER_WORK_PATH_SIZE];

			if (maker_join(path, input->files[file].name, inside, sizeof(inside)))
				mark = mark * 31 + maker_file_size(inside) * 7 + (unsigned long long)maker_file_time(inside);
		}
	return mark;
}

maker_state_t maker_input_state(int input, const char *path, char *detail, size_t size)
{
	static struct
	{
		char path[DISC_MAKER_PATH_SIZE], detail[160];
		unsigned long long mark;
		maker_state_t state;
		int kept;
	} last[DISC_MAKER_INPUTS_MAX];
	const disc_maker_input_t *const asked = &disc_maker_game.inputs[input];
	unsigned long long mark;

	if (size)
		detail[0] = '\0';
	if (!path[0] || (!maker_file_exists(path) && !maker_folder_exists(path)))
		return MAKER_MISSING;
	if (asked->file_count == 0)
		return MAKER_FOUND;
	mark = mark_of(asked, path);
	if (!last[input].kept || last[input].mark != mark || strcmp(last[input].path, path) != 0)
	{
		last[input].detail[0] = '\0';
		last[input].state = look(asked, path, last[input].detail, sizeof(last[input].detail));
		snprintf(last[input].path, sizeof(last[input].path), "%s", path);
		last[input].mark = mark;
		last[input].kept = 1;
	}
	snprintf(detail, size, "%s", last[input].detail);
	return last[input].state;
}

int maker_input_ready(int input, const char *path, const char *folder, char *ready, size_t size)
{
	const disc_maker_input_t *const asked = &disc_maker_game.inputs[input];
	char inside[MAKER_WORK_PATH_SIZE], out[MAKER_WORK_PATH_SIZE];
	FILE *zip;

	snprintf(ready, size, "%s", path);
	if (asked->file_count == 0)
		return 1;
	if (maker_folder_exists(path))
		return asked->file_count > 1 || maker_join(path, asked->files[0].name, ready, size);
	if (asked->file_count == 1 && file_is(path, &asked->files[0]))
		return 1;

	/* a .zip: its files in a folder of the input's own */
	if (!maker_join(folder, asked->id, inside, sizeof(inside)) || !maker_make_folders(inside)
		|| !(zip = fopen(path, "rb")))
		return 0;
	for (int file = 0; file < asked->file_count; file++)
	{
		const disc_maker_file_t *const wanted = &asked->files[file];
		maker_zip_entry_t entry;
		unsigned char *bytes = NULL;
		int written;

		snprintf(ready, size, "%s", wanted->name);
		if (maker_zip_find(zip, wanted->crc32, wanted->size, &entry))
			bytes = maker_zip_read(zip, &entry);
		written = bytes && maker_join(inside, wanted->name, out, sizeof(out)) && maker_write_bytes(out, bytes, wanted->size);
		free(bytes);
		if (!written)
		{
			fclose(zip);
			return 0;
		}
	}
	fclose(zip);
	return snprintf(ready, size, "%s", asked->file_count == 1 ? out : inside) < (int)size;
}

/* ---- the game's programs ---- */

static int in_list(const char *name)
{
	for (int file = 0; file < maker_list_file_count; file++)
		if (strcmp(maker_list_files[file].name, name) == 0)
			return 1;
	return 0;
}

maker_state_t maker_programs_state(const char *programs, char *detail, size_t size)
{
	/* (the three texts are the ones every Saturn disc has: satdisc_iso.c refuses a tree without them, but at the end) */
	static const char *const files[] = { SATDISC_KIT_NAME, KIT_TREE "/" FIRST_READ, KIT_TREE "/" SATDISC_IP_NAME,
		KIT_TREE "/ABS.TXT", KIT_TREE "/BIB.TXT", KIT_TREE "/CPY.TXT" };
	char path[MAKER_WORK_PATH_SIZE], line[512];
	int players = 0;
	FILE *kit;

	if (size)
		detail[0] = '\0';
	if (!maker_folder_exists(programs))
		return MAKER_MISSING;
	for (size_t file = 0; file < sizeof(files) / sizeof(files[0]); file++)
		if (!maker_join(programs, files[file], path, sizeof(path)) || !maker_file_exists(path))
		{
			snprintf(detail, size, "not whole (no %s)", name_of(files[file]));
			return MAKER_WRONG;
		}
	/* The kit's list of the player's files and this program's are written by one build. Of two builds the disc would lack
	   a file, and only after minutes of work. */
	if (!maker_join(programs, SATDISC_KIT_NAME, path, sizeof(path)) || !(kit = fopen(path, "r")))
		return MAKER_WRONG;
	while (fgets(line, sizeof(line), kit))
	{
		if (strncmp(line, KIT_PLAYER, sizeof(KIT_PLAYER) - 1) != 0)
			continue;
		line[strcspn(line, "\r\n")] = '\0';
		players++;
		if (!in_list(line + sizeof(KIT_PLAYER) - 1))
			players = maker_list_file_count + 1;
	}
	fclose(kit);
	if (players == maker_list_file_count)
		return MAKER_FOUND;
	snprintf(detail, size, "of another version than this program");
	return MAKER_WRONG;
}
