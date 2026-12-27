/**
 *    Name:         main.c
 *    Description:  Sends each command of libjanus that sets the CD block's selectors, and each that waits for a flag
 *                  after its answer, back to back with no pause between them, and writes on the SCI what each returned:
 *                  "cd_settings <round> <command> <value>", 0 done. A block answers WAIT to a setting that comes
 *                  before the one before is carried out, so every round starts with a Reset Selector of everything, the
 *                  longest (cheviman/saturn-fullset#1107). cd_settings.py runs it and judges the lines.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>
#include <string.h>

#define ROUNDS		4
#define SAYS_MAX	24

static uint32_t _round;
static uint32_t _sector[2048 / 4];

/* What each command returned, printed at the end: a line on the SCI takes longer than any setting, so one printed
 * between two commands would let the block finish the first. */
static struct {
	const char *name;
	uint32_t round;
	int value;
} _said[1 + (ROUNDS * SAYS_MAX)];
static uint32_t _says;

static void
_say(const char *name, int value)
{
	_said[_says].name = name;
	_said[_says].round = _round;
	_said[_says].value = value;
	_says++;
}

int
main(void)
{
	_say("init", cd_block_init());

	for (_round = 1; _round <= ROUNDS; _round++) {
		/* Each setting that can be answered WAIT right after the longest one, with one that can't between them in the
		 * first pair, as the program that failed sent them (#1107). */
		_say("reset_all", cd_block_cmd_selector_reset(0xFC, 0));
		_say("sector_length", cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048));
		_say("reset", cd_block_cmd_selector_reset(0, 0));
		_say("reset_all_range", cd_block_cmd_selector_reset(0xFC, 0));
		_say("range", cd_block_cmd_filter_range_set(0, 150, 16));
		_say("reset_all_subheader", cd_block_cmd_selector_reset(0xFC, 0));
		_say("subheader", cd_block_cmd_filter_subheader_conditions_set(0, 0, 0, 0, 0, 0, 0));
		_say("reset_all_mode", cd_block_cmd_selector_reset(0xFC, 0));
		_say("mode", cd_block_cmd_filter_mode_set(0, 0));
		_say("reset_all_filter", cd_block_cmd_selector_reset(0xFC, 0));
		_say("filter_connection", cd_block_cmd_filter_connection_set(0, 0, 0xFF, 3));
		_say("reset_all_connection", cd_block_cmd_selector_reset(0xFC, 0));
		_say("connection", cd_block_cmd_cd_dev_connection_set(0));
		_say("toc", cd_block_cmd_toc_get(NULL, NULL));
		_say("end", cd_block_cmd_data_transfer_end());
		_say("subcode", cd_block_cmd_subcode_get(0, NULL, NULL, NULL));
		_say("subcode_end", cd_block_cmd_data_transfer_end());
		/* The disc's first sector, IP.BIN's: a read right after the settings above, as the first file's. */
		_say("sector_read", cd_block_sector_read(150, _sector));
		_say("sector_is_ip", memcmp(_sector, "SEGA", 4));
	}

	for (uint32_t i = 0; i < _says; i++) {
		(void)printf("cd_settings %lu %s %i\n", (unsigned long)_said[i].round, _said[i].name, _said[i].value);
	}
	(void)printf("cd_settings done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
