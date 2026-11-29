/**
 *    Name:         main.c
 *    Description:  Full ISO 9660 names on a disc (#248): the program lists its disc's data folder through the
 *                  primary volume, the tree GFS reads, with libjanus's cdfs_filelist, and reads each file's first
 *                  sector by the record's own sector; finds the names SaturnRingLib's sample "VDP2 - RBG0 Rotation
 *                  Parameters" opens there; and opens every file with fopen by its name in the build's folder (the
 *                  Joliet tree). Each line goes to stdout (the master's SCI), and long_names.py reads them; the
 *                  screen shows the same, shorter, for a console run (P a primary record and the file it points
 *                  at, G a name the sample opens, F fopen of a build name, R the root's A.BIN and ABS.TXT
 *                  sizes, which tell one build's disc from another's on a photo).
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Every file of the data folder (CMakeLists.txt writes them) holds its own name in the build's folder and a
 *    newline, so a line says which file a record points at. What the names must be is long_names.py's: this
 *    program only prints what the disc holds.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <cd-block.h>
#include <fs/cd/cdfs.h>

// The disc's data folder, as the build puts it in the root (FOLDERS data), by its primary volume name: "data" in
// capitals, the same in Level 1 and in full names.
#define DATA_FOLDER		"DATA"

// The entries a folder's list holds: the root's 5 (A.BIN, ABS.TXT, BIB.TXT, CPY.TXT, DATA) and the data folder's 6,
// with room.
#define ENTRIES_MAX		16

// The root's files whose sizes the R line shows: the program's own (it changes with every build) and a text the
// build writes ("empty" and a newline, unless the program brings its own).
#define ROOT_PROGRAM		"A.BIN"
#define ROOT_TEXT		"ABS.TXT"

// The names the sample's code opens through GFS (src/main.cxx, 796552f: new CubeTile("GROUND.BIN") and
// ("CLOUDS.BIN")), in the primary volume.
static const char *const _gfs_names[] = { "GROUND.BIN", "CLOUDS.BIN" };

// The data folder's files by their names in the build's folder (CMakeLists.txt's _files), opened with fopen.
static const char *const _files[] = { "CLOUDS.bin", "GROUND.bin", "TILE.bin", "testgrass.aseprite",
	"testgrass2.aseprite", "overworld_tileset_grass.aseprite" };

#define ARRAY_COUNT(a)		(sizeof(a) / sizeof((a)[0]))

static cdfs_filelist_entry_t _root_entries[ENTRIES_MAX];
static cdfs_filelist_entry_t _data_entries[ENTRIES_MAX];

// The screen's first row (dbgio's VDP2 font, 40 columns); a row or two for each line follow. The version is the
// file's: a photo shows which program ran (SAROO has run one ISO folder's disc for another whose name began the
// same, 29-11-2026).
#define SCREEN_TITLE		"long names 0.2.0 (#248)"

// Aligned: the CD block's transfer writes it 16 bits at a time (#195).
static _Alignas(4) uint8_t _sector[CDFS_SECTOR_SIZE];

// The first line of the file at fad: its first sector up to the newline, or "?" when the sector can't be read.
static void
_first_line(fad_t fad, char *line, size_t size)
{
	if (cd_block_sector_read(fad, _sector) != 0) {
		snprintf(line, size, "?");
		return;
	}

	size_t n = 0;

	while ((n + 1 < size) && (n < CDFS_SECTOR_SIZE) && (_sector[n] != '\n') && (_sector[n] != '\0')) {
		line[n] = (char)_sector[n];
		n++;
	}

	line[n] = '\0';
}

static const cdfs_filelist_entry_t *
_entry_named(const cdfs_filelist_t *list, const char *name)
{
	for (uint32_t i = 0; i < list->entries_count; i++) {
		if (strcmp(list->entries[i].name, name) == 0) {
			return &list->entries[i];
		}
	}

	return NULL;
}

static void
_screen_flush(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	char line[64];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("%s\n", SCREEN_TITLE);
	_screen_flush();

	if (cd_block_init() != 0) {
		printf("FAIL cd_block_init\n");
		dbgio_printf("FAIL cd_block_init\n");
		_screen_flush();
		while (true) {
		}
	}

	cdfs_init();

	cdfs_filelist_t root;
	cdfs_filelist_init(&root, _root_entries, ENTRIES_MAX);
	cdfs_filelist_root_read(&root);

	// The disc itself, by two of its root's sizes: which build's disc ran, on a photo too.
	const cdfs_filelist_entry_t * const program = _entry_named(&root, ROOT_PROGRAM);
	const cdfs_filelist_entry_t * const text = _entry_named(&root, ROOT_TEXT);
	const long program_size = (program != NULL) ? (long)program->size : -1;
	const long text_size = (text != NULL) ? (long)text->size : -1;

	printf("root %s %ld %s %ld\n", ROOT_PROGRAM, program_size, ROOT_TEXT, text_size);
	dbgio_printf("R %s %ld %s %ld\n", ROOT_PROGRAM, program_size, ROOT_TEXT, text_size);

	const cdfs_filelist_entry_t * const data = _entry_named(&root, DATA_FOLDER);

	if ((data == NULL) || (data->type != CDFS_ENTRY_TYPE_DIRECTORY)) {
		printf("FAIL no folder %s in the root (%u entries)\n", DATA_FOLDER, (unsigned int)root.entries_count);
		dbgio_printf("FAIL no folder %s\n", DATA_FOLDER);
	} else {
		cdfs_filelist_t list;
		cdfs_filelist_init(&list, _data_entries, ENTRIES_MAX);
		cdfs_filelist_read(&list, *data);

		// The primary volume's records, in the directory's order: name, size, and the line of the file each
		// points at.
		for (uint32_t i = 0; i < list.entries_count; i++) {
			const cdfs_filelist_entry_t * const e = &list.entries[i];

			_first_line(e->starting_fad, line, sizeof(line));
			printf("primary %s %u: %s\n", e->name, (unsigned int)e->size, line);
			dbgio_printf("P %s\n  = %s\n", e->name, line);
		}

		for (uint32_t i = 0; i < ARRAY_COUNT(_gfs_names); i++) {
			const cdfs_filelist_entry_t * const e = _entry_named(&list, _gfs_names[i]);

			if (e == NULL) {
				printf("find %s: none\n", _gfs_names[i]);
				dbgio_printf("G %s: none\n", _gfs_names[i]);
			} else {
				_first_line(e->starting_fad, line, sizeof(line));
				printf("find %s: %s\n", _gfs_names[i], line);
				dbgio_printf("G %s = %s\n", _gfs_names[i], line);
			}
		}
	}

	// The Joliet tree, by the build's names (libc/sys/file.c's open, #195).
	for (uint32_t i = 0; i < ARRAY_COUNT(_files); i++) {
		char path[48];

		snprintf(path, sizeof(path), "data/%s", _files[i]);

		FILE * const f = fopen(path, "rb");

		if (f == NULL) {
			printf("fopen %s: none\n", path);
			dbgio_printf("F %s: none\n", _files[i]);
			continue;
		}

		size_t n = fread(line, 1, sizeof(line) - 1, f);

		line[n] = '\0';

		char * const newline = strchr(line, '\n');

		if (newline != NULL) {
			*newline = '\0';
		}

		printf("fopen %s: %s\n", path, line);
		dbgio_printf("F %s: %s\n", _files[i], (strcmp(line, _files[i]) == 0) ? "ok" : line);
		fclose(f);
	}

	printf("long_names: done\n");
	dbgio_printf("done\n");
	_screen_flush();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
