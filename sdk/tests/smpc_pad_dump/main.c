/**
 *    Name:         main.c
 *    Description:  The bytes a 3D Control Pad sends, in both of its modes (#747): every collection, each port's
 *                  status byte, ID byte and data bytes as the SMPC gave them, and the last bytes of every
 *                  (port, status, ID) seen, on the screen for a console run through SAROO and on the SCI.
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    ST-169-R1 gives the 3D pad's ID and data in analog mode and says nothing of its digital mode; smpc_test took the
 *    standard pad's (ID 02H, two bytes) for it, unmeasured (#557). The disc shows what the SMPC answers: Janus keeps
 *    each peripheral's bytes as the SMPC sends them (smpc_peripheral_raw_port: the port's status byte, the whole ID byte
 *    in `type`, its low nibble's count in `size`, the data), and the mode switch is flipped by hand, both ways, with a button held in
 *    each. A standard pad on port 2 is the control: its ID and two bytes are the manual's, so a wrong reading of the
 *    bytes shows there first.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"smpc_pad_dump 0.1.0 (#747)"

// ---------- The ports ----------
#define PORT_FIRST		1
#define PORT_COUNT		2
// The data bytes shown of a port, at most: the 15-byte mode's most (ST-169-R1 3.3); more would not fit a row.
#define DATA_SHOWN		15
// The data bytes shown of a seen combination, at most: its line starts with 14 characters ("p1 f1 16 9999 "), and 8
// hex bytes with their spaces are 23 more, inside the 40 columns. A 3D pad sends 6 in analog mode (ST-169-R1).
#define SEEN_DATA_SHOWN		8
// An SCI line: "p1 st f1 id 16 n 1 data " and DATA_SHOWN bytes of three characters, with room to spare.
#define SCI_LINE		96
// The seen combinations kept, at most; the rest are counted in _seen_dropped.
#define SEEN_MAX		8

// ---------- The screen, 40 columns x 28 rows (the 320x224 mode's 8-pixel font) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"

// The rows of the fixed text: the two ports, and the first and the last row of the seen table.
#define ROW_TITLE		1
#define ROW_HINT		2
#define ROW_P2_LABEL		3
#define ROW_P1_LINE		5
#define ROW_P1_DATA		6
#define ROW_P1_DATA2		7
#define ROW_P2_LINE		9
#define ROW_P2_DATA		10
#define ROW_P2_DATA2		11
#define ROW_SEEN_LABEL		13
#define ROW_SEEN_FIRST		14
#define ROW_SEEN_LAST		28
// The data bytes of a port on the first row, at most: 12 hex bytes plus 11 spaces are 35 of the 40 columns.
#define DATA_ROW1_MAX		12

// ---------- The seen table ----------
typedef struct {
	uint8_t		port;
	uint8_t		status;
	uint8_t		id;
	uint32_t	count;
	uint8_t		size;
	uint8_t		data[DATA_SHOWN];
} pad_seen_t;

static pad_seen_t _seen[SEEN_MAX];
static uint32_t _seen_count;
static uint32_t _seen_dropped;

// The last (status, ID, bytes) of each port, and whether it was ever read: a port with nothing there is not printed.
static uint8_t _last_status[PORT_FIRST + PORT_COUNT];
static uint8_t _last_id[PORT_FIRST + PORT_COUNT];
static uint8_t _last_size[PORT_FIRST + PORT_COUNT];
static uint8_t _last_data[PORT_FIRST + PORT_COUNT][DATA_SHOWN];
static bool _last_valid[PORT_FIRST + PORT_COUNT];

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The cursor at the start of a row, at run time: AT() stringifies its arguments, so it only takes literals.
static void
_row_goto(uint32_t row)
{
	dbgio_printf("\x1b[%lu;1H", (unsigned long)row);
}

// A field, and the collection Janus completed in it parsed: true when there was one.
static bool
_field(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	return smpc_peripheral_process();
}

// The hex bytes of a port's data, at most `count`, space separated.
static void
_data_text(char *buf, size_t size, const uint8_t *data, uint8_t count)
{
	size_t used = 0;

	buf[0] = '\0';

	for (uint8_t i = 0; i < count; i++) {
		int written = snprintf(buf + used, size - used, (i == 0) ? "%02x" : " %02x", (unsigned)data[i]);

		if ((written < 0) || ((size_t)written >= size - used)) {
			break;
		}

		used += (size_t)written;
	}
}

// The same bytes as one SCI line: the port's line and its data together.
static void
_data_sci(char *buf, size_t size, const uint8_t *data, uint8_t count)
{
	char text[4 * DATA_SHOWN + 1];

	_data_text(text, sizeof(text), data, count);
	snprintf(buf, size, "data %s", text);
}

// The data bytes of a port, at most DATA_SHOWN, in two rows of DATA_ROW1_MAX bytes: the rest would not fit a row.
static void
_data_rows(const uint8_t *data, uint8_t count, uint32_t row1, uint32_t row2)
{
	char buf[4 * DATA_SHOWN + 1];

	_data_text(buf, sizeof(buf), data, count);

	_row_goto(row1);
	dbgio_printf("%s", buf);

	if (count > DATA_ROW1_MAX) {
		_row_goto(row2);
		dbgio_printf("%s", buf + (3 * DATA_ROW1_MAX));
	}
}

// The combination (port, status, ID) in the table, or NULL: the count of the collections that had it.
static pad_seen_t *
_seen_find(uint8_t port, uint8_t status, uint8_t id)
{
	for (uint32_t i = 0; i < _seen_count; i++) {
		if ((_seen[i].port == port) && (_seen[i].status == status) && (_seen[i].id == id)) {
			return &_seen[i];
		}
	}

	return NULL;
}

// The combination counted: its count up and its last bytes kept; a combination the table has no room for is counted
// in _seen_dropped, so that the bytes of a mode seen only once are not lost.
static void
_seen_add(uint8_t port, uint8_t status, uint8_t id, const uint8_t *data, uint8_t size)
{
	pad_seen_t *entry = _seen_find(port, status, id);

	if (entry == NULL) {
		if (_seen_count >= SEEN_MAX) {
			_seen_dropped++;
			return;
		}

		entry = &_seen[_seen_count++];
		entry->port = port;
		entry->status = status;
		entry->id = id;
		entry->count = 0;
		entry->size = 0;
	}

	entry->count++;
	entry->size = size;

	for (uint8_t i = 0; i < size; i++) {
		entry->data[i] = data[i];
	}
}

// Whether the port's bytes are the ones the last collection had: the SCI is printed only when they are not, so that
// the native's log stays short.
static bool
_port_changed(uint8_t port, uint8_t status, uint8_t id, const uint8_t *data, uint8_t size)
{
	bool changed = !_last_valid[port];

	if (!changed) {
		changed = (_last_status[port] != status) || (_last_id[port] != id) || (_last_size[port] != size);

		for (uint8_t i = 0; (!changed) && (i < size); i++) {
			changed = (_last_data[port][i] != data[i]);
		}
	}

	_last_valid[port] = true;
	_last_status[port] = status;
	_last_id[port] = id;
	_last_size[port] = size;

	for (uint8_t i = 0; i < size; i++) {
		_last_data[port][i] = data[i];
	}

	return changed;
}

// One port's line and its bytes, on the screen and, when they changed, on the SCI.
static void
_port_show(uint8_t port, uint32_t line_row, uint32_t data_row1, uint32_t data_row2)
{
	const smpc_peripheral_port_t *pp = smpc_peripheral_raw_port(port);
	const smpc_peripheral_t *per = pp->peripheral;
	const uint8_t id = per->type;
	const uint8_t size = (uint8_t)((per->size <= DATA_SHOWN) ? per->size : DATA_SHOWN);
	char buf[SCI_LINE];

	snprintf(buf, sizeof(buf), "P%u ST %02x ID %02x N %u", (unsigned)port, (unsigned)pp->status, (unsigned)id,
	    (unsigned)per->connected);

	_row_goto(line_row);
	dbgio_printf("%s", buf);
	_data_rows(per->data, size, data_row1, data_row2);

	if (!_port_changed(port, pp->status, id, per->data, size)) {
		return;
	}

	_data_sci(buf, sizeof(buf), per->data, size);
	printf("p%u st %02x id %02x n %u %s\n", (unsigned)port, (unsigned)pp->status, (unsigned)id,
	    (unsigned)per->connected, buf);
}

// The seen table: one line per combination, its count and its last bytes, and the dropped count on the last row.
// The rows run out at ROW_SEEN_LAST, so the combinations the screen cannot hold are still counted.
static void
_seen_show(void)
{
	dbgio_printf(AT(ROW_SEEN_LABEL, 1) "SEEN: PORT ST ID COUNT LAST BYTES");

	uint32_t row = ROW_SEEN_FIRST;

	for (uint32_t i = 0; (i < _seen_count) && (row < ROW_SEEN_LAST); i++) {
		char buf[48];
		char text[4 * SEEN_DATA_SHOWN + 1];

		const uint8_t shown = (uint8_t)((_seen[i].size <= SEEN_DATA_SHOWN) ? _seen[i].size : SEEN_DATA_SHOWN);

		_data_text(text, sizeof(text), _seen[i].data, shown);
		snprintf(buf, sizeof(buf), "p%u %02x %02x %4lu %s", (unsigned)_seen[i].port, (unsigned)_seen[i].status,
		    (unsigned)_seen[i].id, (unsigned long)_seen[i].count, text);

		_row_goto(row);
		dbgio_printf("%s", buf);
		row++;
	}

	{
		char buf[40];

		snprintf(buf, sizeof(buf), "DROPPED %lu", (unsigned long)_seen_dropped);
		_row_goto(ROW_SEEN_LAST);
		dbgio_printf("%s", buf);
	}
}

// The whole screen, every collection: the fixed rows, the two ports and the seen table.
static void
_screen_show_all(void)
{
	dbgio_printf(CLEAR);
	dbgio_printf(AT(ROW_TITLE, 1) "%s", VERSION);
	dbgio_printf(AT(ROW_HINT, 1) "FLIP THE 3D PAD'S MODE SWITCH BOTH WAYS");
	dbgio_printf(AT(ROW_P2_LABEL, 1) "PORT 2: A STANDARD PAD (THE CONTROL)");

	_port_show(PORT_FIRST, ROW_P1_LINE, ROW_P1_DATA, ROW_P1_DATA2);
	_port_show(PORT_FIRST + 1, ROW_P2_LINE, ROW_P2_DATA, ROW_P2_DATA2);
	_seen_show();

	_screen_show();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf(CLEAR);
	printf("%s\n", VERSION);

	smpc_peripheral_init();

	for (;;) {
		if (!_field()) {
			continue;
		}

		for (uint8_t p = PORT_FIRST; p < PORT_FIRST + PORT_COUNT; p++) {
			const smpc_peripheral_port_t *pp = smpc_peripheral_raw_port(p);
			const smpc_peripheral_t *per = pp->peripheral;

			_seen_add(p, pp->status, per->type, per->data,
			    (uint8_t)((per->size <= DATA_SHOWN) ? per->size : DATA_SHOWN));
		}

		_screen_show_all();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
