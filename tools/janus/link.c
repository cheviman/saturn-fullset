/**
 *    Name:         link.c
 *    Description:  The PC's side of docs/pc-link.md over port.h's line: a command, its data and its check in one go, and
 *                  then the answer, one at a time
 *    Version:      0.1.1
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.1.1: #1215), 27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "port.h"

#define HEAD_BYTES 9
#define HEAD_LONG_BYTES 13
#define LOG_HEAD_BYTES 9
#define LOG_ROOM 1024u	/* an answer's: 0.2 seconds at 52488 bits a second */
/* A program whose own handlers take over a character's time loses one now and then (docs/pc-link.md, section 1), and the
   console says so: nothing of a damaged command was used, so it goes again. */
#define SEND_TRIES 4

static uint8_t check_of(uint8_t check, const uint8_t *data, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		check ^= data[i];
		for (int bit = 0; bit < 8; bit++) check = (uint8_t)((check & 0x80) ? (check << 1) ^ 0x07 : check << 1);
	}
	return check;
}

static void put_long(uint8_t *at, uint32_t value)
{
	for (int i = 0; i < 4; i++) at[i] = (uint8_t)(value >> (24 - 8 * i));
}

uint32_t link_long(const uint8_t *at)
{
	return ((uint32_t)at[0] << 24) | ((uint32_t)at[1] << 16) | ((uint32_t)at[2] << 8) | at[3];
}

const char *link_status_text(int status)
{
	static const char *const TEXTS[] = {
		"done", "it came damaged (the check)", "a part of it was lost on the line", "the address isn't the PC's to write",
		"it doesn't fit in the server's staging buffer", "the program registers no such asset",
		"it has another size in the program", "the program was built with another version of it",
		"a value of the command is wrong"
	};
	if (status == LINK_SILENT) return "the console didn't answer";
	if (status == LINK_DAMAGED) return "the console's answer came damaged";
	return (status >= 0 && (size_t)status < sizeof(TEXTS) / sizeof(TEXTS[0])) ? TEXTS[status] : "an answer with no meaning";
}

static int head_send(uint8_t command, uint32_t address, uint32_t size)
{
	uint8_t head[HEAD_BYTES] = { command };
	put_long(&head[1], address);
	put_long(&head[5], size);
	return port_write(head, sizeof(head));
}

static int take(const link_line *l, uint8_t *data, uint32_t size)
{
	return port_read(data, size, l->wait_ms) == (int)size ? LINK_OK : LINK_SILENT;
}

int link_ask(const link_line *l, uint8_t command, uint32_t value, uint8_t *answer)
{
	uint8_t start[2], check;
	if (head_send(command, value, 0) != 0 || take(l, start, 1) != LINK_OK || start[0] != 0) return LINK_SILENT;
	if (take(l, &start[1], 1) != LINK_OK || take(l, answer, start[1]) != LINK_OK || take(l, &check, 1) != LINK_OK)
		return LINK_SILENT;
	return check_of(0, answer, start[1]) == check ? start[1] : LINK_DAMAGED;
}

static int send_once(const link_line *l, uint8_t command, uint32_t address, const uint8_t *data, uint32_t size, uint32_t word)
{
	uint8_t head[HEAD_LONG_BYTES] = { command };
	uint8_t status;
	size_t head_size = command == LINK_UPLOAD ? HEAD_BYTES : HEAD_LONG_BYTES;
	put_long(&head[1], address);
	put_long(&head[5], size);
	put_long(&head[9], word);
	/* The cartridge's commands check their data alone; an asset's, the command too. */
	uint8_t check = check_of(command == LINK_ASSET ? check_of(0, head, head_size) : 0, data, size);
	/* 10 bits a character; what a port's own buffers hold is still on its way when the last write comes back. */
	unsigned long line_ms = (unsigned long)((size + 14ull) * 10000ull / l->speed);
	if (port_write(head, head_size) != 0 || (size > 0 && port_write(data, size) != 0) || port_write(&check, 1) != 0
		|| port_read(&status, 1, (unsigned)(l->wait_ms + line_ms * 2)) != 1)
		return LINK_SILENT;
	return status;
}

const char *link_speed_note(unsigned long speed)
{
	return speed > LINK_SPEED_INTERRUPT_MAX
		? " (a server receiving by interrupt opens at no more than 74574: this rate needs one by polling or by DMA, docs/pc-link.md)"
		: "";
}

int link_send(const link_line *l, uint8_t command, uint32_t address, const uint8_t *data, uint32_t size, uint32_t word)
{
	int status = 0;
	for (int i = 0; i < SEND_TRIES; i++) {
		if (i > 0) fprintf(stderr, "janus: %s: sent again\n", link_status_text(status));
		status = send_once(l, command, address, data, size, word);
		if (status != LINK_STATUS_CHECK && status != LINK_STATUS_LINE) break;
	}
	return status;
}

int link_read(const link_line *l, uint32_t address, uint8_t *data, uint32_t size)
{
	uint8_t check;
	if (head_send(LINK_DOWNLOAD, address, size) != 0 || take(l, data, size) != LINK_OK || take(l, &check, 1) != LINK_OK)
		return LINK_SILENT;
	return check_of(0, data, size) == check ? LINK_OK : LINK_DAMAGED;
}

int link_log(link_line *l, uint8_t *data, uint32_t room)
{
	uint8_t head[LOG_HEAD_BYTES], check;
	if (head_send(LINK_LOG, l->log_at, room) != 0 || take(l, head, sizeof(head)) != LINK_OK || head[0] != 0) return LINK_SILENT;
	uint32_t first = link_long(&head[1]), count = link_long(&head[5]);
	if (count > room) return LINK_DAMAGED;
	if (take(l, data, count) != LINK_OK || take(l, &check, 1) != LINK_OK) return LINK_SILENT;
	if (check_of(check_of(0, &head[1], sizeof(head) - 1), data, count) != check) return LINK_DAMAGED;
	/* Another program's count is another: what it says is what holds. */
	l->log_at = first + count;
	return (int)count;
}

int link_log_print(link_line *l)
{
	uint8_t data[LOG_ROOM];
	int count;
	do {
		count = link_log(l, data, sizeof(data));
		if (count > 0) fwrite(data, 1, (size_t)count, stdout);
	} while (count == (int)sizeof(data));
	fflush(stdout);
	return count < 0 ? count : LINK_OK;
}

int link_number(const char *text, unsigned long *value)
{
	char *end;
	if (!isdigit((unsigned char)text[0])) return -1;
	*value = strtoul(text, &end, 10);
	return (*end == '\0' && *value > 0 && *value <= 10000000ul) ? 0 : -1;
}
