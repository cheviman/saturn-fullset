/**
 *    Name:         link.h
 *    Description:  The PC's side of docs/pc-link.md over port.h's line, for janus reload (#28), janus log (#1080) and the
 *                  MCP's console target (#900)
 *    Version:      0.3.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.3.0: what to say of a rate no interrupt server opens at, #1215), 28-12-2026 (0.2.0: 45H, #1090), 27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_LINK_H
#define JANUS_LINK_H

#include <stddef.h>
#include <stdint.h>

/* libjanus's kernel/link/pc_link-internal.h has the same. */
#define LINK_DOWNLOAD 0x01
#define LINK_UPLOAD 0x02
#define LINK_EXECUTE 0x06
#define LINK_INFO 0x40
#define LINK_ASSET_INFO 0x41
#define LINK_ASSET 0x42
#define LINK_LOG 0x43
#define LINK_DEBUG 0x44
#define LINK_PICTURE 0x45
#define LINK_VERSION 1
#define LINK_ANSWER_MAX 255

#define LINK_SPEED_DEFAULT 9600ul	/* PC_LINK_RATE_DEFAULT, and libssusb's */
#define LINK_WAIT_DEFAULT 10ul	/* seconds */
/* The fastest a server opens by interrupt, at 352 dots (#1215); 69,985 at 320. Above it, polling or DMA (pc_link.h). */
#define LINK_SPEED_INTERRUPT_MAX 74574ul

/* What the functions say besides a status, which is 1 to 255. */
#define LINK_OK 0
#define LINK_SILENT (-1)	/* no answer, or not a whole one */
#define LINK_DAMAGED (-2)	/* one with a check that isn't right */
/* The console's, for a command that came damaged. */
#define LINK_STATUS_CHECK 1
#define LINK_STATUS_LINE 2
/* And for one that isn't done. */
#define LINK_STATUS_ADDRESS 3
#define LINK_STATUS_ROOM 4

typedef struct {
	unsigned long speed;
	unsigned wait_ms;
	uint32_t log_at;	/* the log's bytes read so far, as the console counts them */
} link_line;

uint32_t link_long(const uint8_t *at);
const char *link_status_text(int status);

/* What to add to "the program doesn't answer" at a rate an interrupt server refuses: "" for a lower one. */
const char *link_speed_note(unsigned long speed);

/* LINK_INFO's or LINK_ASSET_INFO's answer: how many bytes it has, 0 to LINK_ANSWER_MAX, or below 0. */
int link_ask(const link_line *l, uint8_t command, uint32_t value, uint8_t *answer);
/* An upload, an execute (word 0) or an asset (word its layout), all of it, and again when
   it came damaged: LINK_OK, a status, or below 0. */
int link_send(const link_line *l, uint8_t command, uint32_t address, const uint8_t *data, uint32_t size, uint32_t word);
/* A download. The console says nothing of memory it doesn't read: LINK_SILENT after the wait. */
int link_read(const link_line *l, uint32_t address, uint8_t *data, uint32_t size);
/* The log's next bytes, room at most: how many, or below 0, and then the same ones come the next time. */
int link_log(link_line *l, uint8_t *data, uint32_t room);
/* All there is of it to stdout; below 0 when the console doesn't answer. */
int link_log_print(link_line *l);

/* A decimal number, 1 to 10000000; -1 when it isn't. */
int link_number(const char *text, unsigned long *value);

#endif
