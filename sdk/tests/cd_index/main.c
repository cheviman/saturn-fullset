/**
 *    Name:         main.c
 *    Description:  A folder's files found from memory (cdfs_index_make(), #1115): every file of the disc looked up with a
 *                  read hook set, as libcodec's is while it plays a stream, first on the disc and then by the index. It
 *                  writes on the SCI what each step gave and how many sectors it read: "cd_index <step> <value> <reads>".
 *                  cd_index.py makes the files, runs it and judges the lines.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The control: CD_INDEX_NONE makes no index, and the steps that must read nothing read.
 */

#include <janus.h>

#include <cd-block/read.h>
#include <errno.h>
#include <fs/cd/cdfs.h>
#include <stdio.h>

#define FILES		16
#define NAME_LENGTH	24
#define CAPACITY	128
#define STEPS_MAX	16
// Not an ISO 9660 name: the disc has a Joliet tree by it, with two UCS-2 letters that are two and three bytes in UTF-8.
#define LONG_NAME	"A\xC3\xB1o \xE2\x82\xAC long name.text"

static cdfs_path_entry_t _found[FILES + 1];
static cdfs_index_entry_t _files[CAPACITY];
static uint32_t _reads;

static struct {
	const char *name;
	int value;
	uint32_t reads;
} _said[STEPS_MAX];
static uint32_t _says;

static void
_say(const char *name, int value)
{
	_said[_says].name = name;
	_said[_says].value = value;
	_said[_says].reads = _reads;
	_says++;
	_reads = 0;
}

static int
_hook(fad_t fad, void *buffer, uint32_t length)
{
	_reads++;
	cd_block_read_hook_set(NULL);

	const int ret = cd_block_sectors_read(fad, buffer, length);

	cd_block_read_hook_set(_hook);
	return ret;
}

static const char *
_name(uint32_t i)
{
	static char name[NAME_LENGTH];

	(void)snprintf(name, sizeof(name), "F%02lu.BIN", (unsigned long)i);
	return (i < FILES) ? name : LONG_NAME;
}

// How many of the files aren't found, or aren't what the first look on the disc gave.
static int
_wrong(bool first)
{
	int wrong = 0;

	for (uint32_t i = 0; i <= FILES; i++) {
		cdfs_path_entry_t entry = { 0 };

		if (cdfs_path_find(_name(i), &entry) != 0 || entry.type != CDFS_ENTRY_TYPE_FILE) {
			wrong++;
		} else if (first) {
			_found[i] = entry;
			wrong += (entry.size != (i + 1) * 100);
		} else {
			wrong += (entry.starting_fad != _found[i].starting_fad || entry.size != _found[i].size);
		}
	}
	return wrong;
}

int
main(void)
{
	cdfs_path_entry_t entry;

	_say("init", cd_block_init());
	cd_block_read_hook_set(_hook);
	_say("disc", _wrong(true));
	_say("small", cdfs_index_make("/", _files, 8) == -ENOSPC);
	_say("small_find", _wrong(false));
#ifndef CD_INDEX_NONE
	_say("make", cdfs_index_make("/", _files, CAPACITY));
#else
	_say("make", 0);
#endif
	_say("index", _wrong(false));
	_say("dots", cdfs_path_find("/./F07.BIN", &entry) == 0 && entry.starting_fad == _found[7].starting_fad);
	_say("missing", cdfs_path_find("NOTHERE.BIN", &entry) == -ENOENT);
	_say("root", cdfs_path_find("/", &entry) == 0 && entry.type == CDFS_ENTRY_TYPE_DIRECTORY);
	_say("again", cd_block_init());
	_say("after_init", _wrong(false));

	for (uint32_t i = 0; i < _says; i++) {
		(void)printf("cd_index %s %i %lu\n", _said[i].name, _said[i].value, (unsigned long)_said[i].reads);
	}
	(void)printf("cd_index done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
