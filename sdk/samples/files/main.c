/**
 *    Name:         main.c
 *    Description:  The disc's root folder on screen, read with cdfs_filelist_root_read() and scrolled with
 *                  libmenu: libyaul-examples' cd-block example (Israel Jacquez) ported to Janus (#80). Up
 *                  and Down move the cursor, and repeat when held; A reads the file under it into low work
 *                  RAM and shows its size and its first line. files_sample.py checks the listing, name by
 *                  name, against the disc's own root folder.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <scroll_menu.h>

//ok, 03-12-2026
/* The list's rows, from the top of the screen: libmenu draws one a row */
#define VIEW_ROWS (16)
/* A held Up or Down moves once, again after REPEAT_DELAY fields and then every REPEAT_PERIOD: ours, for a
 * list a pad can both step through and cross. The example moved on libyaul's held, which was "pressed
 * this frame" (#36); Janus's held is true while the button stays down */
#define REPEAT_DELAY  (15)
#define REPEAT_PERIOD (3)
/* The bytes of a loaded file's first line that fit a row under the list */
#define LINE_CHARS    (38)

static menu_entry_t _menu_entries[VIEW_ROWS];

static smpc_peripheral_digital_t _digital;

static cdfs_filelist_t _filelist;

static char _status[2][LINE_CHARS + 1];

static void _menu_input(scroll_menu_t *menu);
static void _menu_update(scroll_menu_t *menu);
static void _menu_action(void *work, menu_entry_t *menu_entry);

int
main(void)
{
	cdfs_filelist_entry_t * const filelist_entries = cdfs_entries_alloc(-1);
	assert(filelist_entries != NULL);

#ifdef FILES_POOL_FILL
	/* The test's: the pool holding what a console's work RAM may hold, not the emulator's zeros */
	(void)memset(filelist_entries, FILES_POOL_FILL, sizeof(cdfs_filelist_entry_t) * CDFS_FILELIST_ENTRIES_COUNT);
#endif /* FILES_POOL_FILL */

	cdfs_config_default_set();
	cdfs_filelist_init(&_filelist, filelist_entries, -1);
	cdfs_filelist_root_read(&_filelist);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	scroll_menu_t menu;

	scroll_menu_init(&menu);
	scroll_menu_input_set(&menu, _menu_input);
	scroll_menu_update_set(&menu, _menu_update);
	scroll_menu_entries_set(&menu, _menu_entries, VIEW_ROWS);

	menu.view_height = VIEW_ROWS;
	menu.top_index = 0;
	/* A root that could not be read has no entry: -1 here would put the cursor before the list */
	menu.bottom_index = (_filelist.entries_count > 0) ? (_filelist.entries_count - 1) : 0;

	menu.flags = SCROLL_MENU_ENABLED | SCROLL_MENU_INPUT_ENABLED;

	while (true) {
		smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &_digital);

		dbgio_printf("\x1b[H\x1b[2J");

		scroll_menu_update(&menu);

		dbgio_printf("\n%lu entries\n%s\n%s\n", _filelist.entries_count, _status[0], _status[1]);

		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 15));

	cd_block_init();

	smpc_peripheral_init();

	vdp2_tvmd_display_set();
}

static void
_menu_input(scroll_menu_t *menu)
{
	static uint32_t held_fields = 0;

	const bool up = _digital.pressed.button.up;
	const bool down = _digital.pressed.button.down;

	held_fields = (up || down) ? (held_fields + 1) : 0;

	const bool step = (held_fields == 1) ||
	    ((held_fields > REPEAT_DELAY) && (((held_fields - REPEAT_DELAY) % REPEAT_PERIOD) == 0));

	if (step && down) {
		scroll_menu_cursor_down(menu);
	} else if (step && up) {
		scroll_menu_cursor_up(menu);
	} else if (_digital.pressed.button.a && !_digital.previous.pressed.button.a) {
		scroll_menu_action_call(menu);
	}
}

static void
_menu_update(scroll_menu_t *menu)
{
	for (uint32_t i = 0; i < VIEW_ROWS; i++) {
		menu_entry_t * const menu_entry = &_menu_entries[i];

		const uint32_t y = scroll_menu_local_cursor(menu) + i;

		/* Past the list, the pool holds whatever the work RAM held: the example printed it as names
		 * until upstream's 5b430f1 (#80) */
#ifndef FILES_CONTROL_UNCHECKED
		if (y >= _filelist.entries_count) {
			menu_entry->label[0] = '\0';
			menu_entry->action_fn = NULL;

			continue;
		}
#endif /* FILES_CONTROL_UNCHECKED */

		(void)strlcpy(menu_entry->label, _filelist.entries[y].name, sizeof(menu_entry->label));
		menu_entry->action_fn = _menu_action;
	}
}

static void
_menu_action(void *work, menu_entry_t *menu_entry __unused)
{
	scroll_menu_t * const menu = work;

	const uint32_t i = scroll_menu_cursor(menu);
	const cdfs_filelist_entry_t * const entry = &_filelist.entries[i];

	_status[1][0] = '\0';

	if (entry->type == CDFS_ENTRY_TYPE_DIRECTORY) {
		(void)snprintf(_status[0], sizeof(_status[0]), "%s is a folder", entry->name);

		return;
	}

	if (entry->size > LWRAM_SIZE) {
		(void)snprintf(_status[0], sizeof(_status[0]), "%s: past low work RAM", entry->name);

		return;
	}

	char * const loaded = (char *)LWRAM(0);

	/* cd_block_sectors_read() takes no empty read */
	if ((entry->size > 0) && (cd_block_sectors_read(entry->starting_fad, loaded, entry->size) != 0)) {
		(void)snprintf(_status[0], sizeof(_status[0]), "%s: read error", entry->name);

		return;
	}

	(void)snprintf(_status[0], sizeof(_status[0]), "%s: %lu bytes", entry->name, (unsigned long)entry->size);

	uint32_t n;
	for (n = 0; (n < LINE_CHARS) && (n < entry->size) && (loaded[n] >= ' ') && (loaded[n] <= '~'); n++) {
		_status[1][n] = loaded[n];
	}

	_status[1][n] = '\0';
}
