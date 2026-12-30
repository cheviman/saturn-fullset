/**
 *    Name:         console.c
 *    Description:  janus run --mcp --port (#900): the emulator's MCP tools, by their names and shapes, answered by a real
 *                  Saturn over the PC link (docs/pc-link.md), and by gdb's stub on the same line for what needs the program
 *                  stopped
 *    Version:      0.2.1
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.2.1: #1215), 28-12-2026 (0.1.1: the caller's files inside one folder; 0.1.2: a session begins as gdb's does, #1127; 0.2.0:
 *                  the frame composed on the PC, #1090)
 *    Author:       Sebastian Toyos
 *
 *    Nothing here knows more of the machine than the line says. A value the console can't give (the frame's number, the
 *    slave's registers) is null or an error with its reason, and never one that looks like the emulator's.
 *
 *    An address comes from an agent and goes to a real machine, where reading a register may change it, so only the
 *    memories of REGIONS are read. DEVICES names the rest, to say what a read there does.
 *
 *    A path comes from the same agent, which may have read hostile text, and load sends what it reads out over the line: so
 *    every file is inside one folder, the project's or --files', by path_within, and is of a kind this server has to do with.
 *    What is written is a new file, and its extension one that nothing runs.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "console.h"
#include "host.h"
#include "framecheck.h"
#include "link.h"
#include "picture.h"
#include "port.h"

#define SERVER_NAME "saturn-console"
#define SERVER_VERSION "0.2.0"
#define PROTOCOL_DEFAULT "2025-06-18"

#define PARSE_ERROR (-32700)
#define INVALID_REQUEST (-32600)
#define METHOD_NOT_FOUND (-32601)
#define INVALID_PARAMS (-32602)

#define PARTITION_MASK 0xE0000000u
#define PARTITION_THROUGH 0x20000000u
#define PROGRAM_START 0x06004000u
#define HWRAM_START 0x06000000u
#define HWRAM_END 0x06100000u

#define READ_MAX 65536u	/* the emulator's read_memory's */
#define PIECE 4096u	/* a transfer's: the log is asked for between two (docs/pc-link.md, section 4) */
#define PACKET_DATA 256u	/* bytes in one of gdb's packets: the stub's buffer has 2048 characters */
#define POINTS_MAX 16
#define LOG_LINES_MAX 2000	/* the emulator's log's */
#define START_TRIES 4
#define STOP_WAIT_MS 2000
#define POLL_MS 20

#define STOP_CHARACTER 0x03
#define SIGNAL_INTERRUPT 2
#define SIGNAL_TRAP 5

enum { DEBUG_NONE, DEBUG_RUNNING, DEBUG_STOPPED };

/* gdb's order for an SH-2 (the stub's sh2.c): r0 to r15 and these. */
enum { REG_PC = 16, REG_PR, REG_GBR, REG_VBR, REG_MACH, REG_MACL, REG_SR, REG_COUNT };
static const char *const REGISTERS[REG_COUNT] = {
	"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
	"pc", "pr", "gbr", "vbr", "mach", "macl", "sr"
};

typedef struct {
	const char *name;
	uint32_t start, size;
	int writable;
} region;

/* libjanus's kernel/link/pc_link_core.c has the same, with the emulator's names. */
static const region REGIONS[] = {
	{ "wram-low", 0x00200000, 0x00100000, 1 },
	{ "sound-ram", 0x05A00000, 0x00080000, 1 },
	{ "vdp1-vram", 0x05C00000, 0x00080000, 1 },
	{ "vdp1-framebuffer", 0x05C80000, 0x00040000, 0 },
	{ "vdp2-vram", 0x05E00000, 0x00080000, 1 },
	{ "cram", 0x05F00000, 0x00001000, 0 },
	{ "wram-high", HWRAM_START, 0x00100000, 1 }
};
#define REGIONS_COUNT (sizeof(REGIONS) / sizeof(REGIONS[0]))
#define FRAMEBUFFER 3

/* What an agent may ask for that isn't read, and why. The first that holds the address. */
static const struct {
	uint32_t start, end;	/* the last byte */
	const char *what;
} DEVICES[] = {
	{ 0xFFFFFE00, 0xFFFFFE05, "the CPU's SCI: it is this very line, and a read of RDR or SSR takes a character of it" },
	{ 0xFFFFFE00, 0xFFFFFFFF, "the CPU's on-chip registers: reading some of them arms the clear of a flag the program waits for" },
	{ 0x00000000, 0x0007FFFF, "the boot ROM: the link doesn't serve it" },
	{ 0x00100000, 0x0010007F, "the SMPC's registers: SF and OREG are a command's answer the program may be waiting for" },
	{ 0x00180000, 0x0018FFFF, "the backup memory: the link doesn't serve it" },
	{ 0x02000000, 0x057FFFFF, "the cartridge's space: the link doesn't serve it, and a register there may change when read" },
	{ 0x05800000, 0x058FFFFF, "the CD block: its data port gives the next word of a transfer to whoever reads it, and HIRQ and CR1 to CR4 are the program's answers" },
	{ 0x05B00000, 0x05B00FFF, "the SCSP's registers: MIDI's input and the monitored slot change when read" },
	{ 0x05D00000, 0x05D00017, "the VDP1's registers: the link doesn't serve them" },
	{ 0x05F80000, 0x05F8011F, "the VDP2's registers: a read of TVSTAT clears the external latch's flag" },
	{ 0x05FE0000, 0x05FE00CF, "the SCU's registers: the DSP's data port moves on with each read, and IST is the interrupts' state" }
};

/* The emulator's tools the line can't do, by name. */
static const struct {
	const char *name, *why;
} ABSENT[] = {
	{ "run", "the console's frames go by on their own, and nothing on the line counts them: use resume, and pause to stop" },
	{ "input", "the pads are in the console's own ports: someone has to press them" },
	{ "add_watchpoint", "gdb's stub has breakpoints only: find the write in the emulator, where the same disc runs" },
	{ "step_back", "a real machine doesn't go back: use the emulator" },
	{ "run_back_to_write", "a real machine doesn't go back: use the emulator" },
	{ "history", "a real machine doesn't go back: use the emulator" },
	{ "save_state", "a real machine's state can't be taken whole: use the emulator" },
	{ "load_state", "a real machine's state can't be put back: use the emulator" },
	{ "trace", "the last instructions aren't kept by the CPU: use the emulator" },
	{ "disassemble", "read_memory gives the bytes, and sh2eb-elf-objdump -d the program's ELF" },
	{ "sound_slots", "the SCSP's registers aren't read over the line: some change when read" },
	{ "cd_drive", "the CD block's registers aren't read over the line: they are the program's answers" },
	{ "vdp1_list", "read_memory of vdp1-vram gives the list's words, undecoded: the emulator decodes the same list" },
	{ "vdp1_dots", "the VDP1 doesn't say which command drew a dot: use the emulator" },
	{ "vdp2_screens", "the VDP2's registers can't be read back (all but a few are write-only): the program's shadow of them can, by its symbol" },
	{ "vdp2_cycles", "the VDP2's cycle patterns can't be read back (write-only): use the emulator" },
	{ "vram_map", "it comes from registers that can't be read back: use the emulator" },
	{ "heaps", "it is read from the emulated machine: use the emulator" },
	{ "alerts", "nothing watches the bus of a real console: use the emulator" },
	{ "propose_issue", "its evidence is the emulator's: write the issue with the log and the memory read here" }
};

typedef struct {
	int id;
	uint32_t address;
	unsigned long hits;
	int planted;
} point;

typedef struct {
	const char *port;
	const char *files;	/* the folder its files are in, or NULL: it takes none */
	link_line line;
	int open;
	int listening;		/* the server answered the last time */
	uint32_t assets, staging;
	int debug, signal;
	int greeted;		/* the stub has this session's qSupported */
	/* The stop as status says it. */
	const char *stop_kind;
	uint32_t stop_pc;
	int stop_id;
	int stop_told;		/* a tool has answered with it */
	point points[POINTS_MAX];
	int points_count, next_id;
	unsigned long writes;
	char *elf;		/* what load sent, or NULL */
	/* The log's lines: the last LOG_LINES_MAX, and the one that hasn't ended. */
	char *lines[LOG_LINES_MAX];
	unsigned long lines_count;
	char *partial;
	size_t partial_size;
	char symbol[128];	/* the last one found, as the ELF has it */
	char error[640];
} console;

/* ---- answers ---- */

static cJSON *text_answer(char *text, int is_error)
{
	cJSON *result = cJSON_CreateObject(), *content = cJSON_AddArrayToObject(result, "content"), *one = cJSON_CreateObject();
	cJSON_AddStringToObject(one, "type", "text");
	cJSON_AddStringToObject(one, "text", text ? text : "");
	cJSON_AddItemToArray(content, one);
	cJSON_AddBoolToObject(result, "isError", is_error);
	return result;
}

static cJSON *object_answer(cJSON *object)
{
	char *text = cJSON_PrintUnformatted(object);
	cJSON *result = text_answer(text, 0);
	free(text);
	cJSON_Delete(object);
	return result;
}

/* Why the call can't be done: kept in the console, and NULL or 0 comes back to the tool. */
static int refuse(console *c, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vsnprintf(c->error, sizeof(c->error), format, args);
	va_end(args);
	return 0;
}

static void add_hex(cJSON *object, const char *name, uint32_t value)
{
	char text[9];
	snprintf(text, sizeof(text), "%08lX", (unsigned long)value);
	cJSON_AddStringToObject(object, name, text);
}

static uint32_t hex_digit(char c)
{
	return (uint32_t)(isdigit((unsigned char)c) ? c - '0' : tolower((unsigned char)c) - 'a' + 10);
}

static int hex_number(const char *text, uint32_t *value)
{
	if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) text += 2;
	size_t length = strlen(text);
	if (length == 0 || length > 8) return 0;
	*value = 0;
	for (; *text; text++) {
		if (!isxdigit((unsigned char)*text)) return 0;
		*value = *value << 4 | hex_digit(*text);
	}
	return 1;
}

static int address_get(console *c, const cJSON *item, uint32_t *address)
{
	if (cJSON_IsString(item)) {
		return hex_number(item->valuestring, address) ? 1 : refuse(c, "address: not a hex address of up to 8 digits");
	}
	if (!cJSON_IsNumber(item)) return refuse(c, "address: expected a hex string or integer");
	if (!(item->valuedouble >= 0 && item->valuedouble <= 4294967295.0) || item->valuedouble != (double)(uint32_t)item->valuedouble)
		return refuse(c, "address: not a 32-bit address");
	*address = (uint32_t)item->valuedouble;
	return 1;
}

static int count_get(console *c, const cJSON *item, const char *name, uint32_t least, uint32_t most, uint32_t *value)
{
	if (!cJSON_IsNumber(item)) return refuse(c, "%s: expected a number", name);
	if (!(item->valuedouble >= least && item->valuedouble <= most) || item->valuedouble != (double)(uint32_t)item->valuedouble)
		return refuse(c, "%s must be between %lu and %lu", name, (unsigned long)least, (unsigned long)most);
	*value = (uint32_t)item->valuedouble;
	return 1;
}

/* The two SH-2s share all the link reads, so either is the master's answer; what is each one's own isn't read at all. */
static int cpu_is(const cJSON *args, const char *name)
{
	const cJSON *cpu = cJSON_GetObjectItemCaseSensitive(args, "cpu");
	return cJSON_IsString(cpu) && strcmp(cpu->valuestring, name) == 0;
}

/* ---- the line ---- */

static int line_open(console *c)
{
	if (c->open) return 1;
	if (port_open(c->port, c->line.speed) != 0)
		return refuse(c, "the port %s doesn't open: is it this one, and does another program (janus reload, janus log, gdb) have it?", c->port);
	c->open = 1;
	return 1;
}

static int silent(console *c, int status)
{
	c->listening = 0;
	port_drain();
	return refuse(c, "%s at %s, %lu bits a second: the program there has to have the PC link's server open (pc_link_open(), "
		"docs/pc-link.md) at that rate%s", link_status_text(status), c->port, c->line.speed, link_speed_note(c->line.speed));
}

static void log_line_add(console *c, const char *text, size_t size)
{
	char **slot = &c->lines[c->lines_count % LOG_LINES_MAX];
	free(*slot);
	*slot = (char *)malloc(size + 1);
	if (!*slot) return;
	memcpy(*slot, text, size);
	(*slot)[size] = '\0';
	c->lines_count++;
}

/* All the log there is, into the lines. */
static int log_take(console *c)
{
	uint8_t data[1024];
	int count = 0;
	do {
		/* A command that loses a character has no answer: the same bytes come when it is asked again. */
		for (int i = 0; i < 2; i++) {
			if ((count = link_log(&c->line, data, sizeof(data))) >= 0) break;
			port_drain();
		}
		for (int i = 0; i < count; i++) {
			if (data[i] == '\n') {
				if (c->partial_size > 0 && c->partial[c->partial_size - 1] == '\r') c->partial_size--;
				log_line_add(c, c->partial ? c->partial : "", c->partial_size);
				c->partial_size = 0;
				continue;
			}
			if (c->partial_size % 256 == 0) {
				char *more = (char *)realloc(c->partial, c->partial_size + 256);
				if (!more) return refuse(c, "no memory");
				c->partial = more;
			}
			c->partial[c->partial_size++] = (char)data[i];
		}
	} while (count == (int)sizeof(data));
	return count < 0 ? silent(c, count) : 1;
}

static int packet_raw(console *c, const char *data, char *reply, size_t room);
static int registers_read(console *c, uint32_t *values);

/* The server's DEBUG: 1, this side asks for the state and wants no packet it didn't ask for. A program built before 44H
   says nothing. */
static void debug_look(console *c)
{
	uint8_t answer[LINK_ANSWER_MAX];
	link_line brief = c->line;
	brief.wait_ms = c->line.wait_ms < 1000 ? c->line.wait_ms : 1000;
	int size = link_ask(&brief, LINK_DEBUG, 1, answer);
	c->debug = size == 2 ? answer[0] : DEBUG_NONE;
	c->signal = size == 2 ? answer[1] : 0;
}

/* A session begins as gdb's does, with qSupported: the program takes out the breakpoints of the one before, and the stub's
   list of them (#1091). Without it one a dead session left in that list is answered OK when asked again, and isn't planted
   (#1127). Sent at the first stop: the stub reads packets only then, and no breakpoint is planted before one. The answer is
   empty, and any 'q' tells the program that this side waits for the stops' packets, so DEBUG says again that it doesn't. */
static int session_greet(console *c)
{
	char reply[64];
	if (!packet_raw(c, "qSupported", reply, sizeof(reply))) return 0;
	debug_look(c);
	c->greeted = 1;
	return 1;
}

/* The server's INFO and the debugger's state. A stop that came since the last call is looked at here. */
static int console_look(console *c)
{
	uint8_t answer[LINK_ANSWER_MAX];
	if (!line_open(c)) return 0;
	int size = link_ask(&c->line, LINK_INFO, 0, answer);
	if (size < 8) {
		/* A character on the line, or a program that has just started, may have left the server waiting for quiet. */
		port_drain();
		size = link_ask(&c->line, LINK_INFO, 0, answer);
	}
	if (size < 8) return silent(c, size < 0 ? size : LINK_DAMAGED);
	if (answer[0] != LINK_VERSION) return refuse(c, "the program speaks version %u of the link and this janus version %u", answer[0], LINK_VERSION);
	c->assets = link_long(answer) & 0xFFFFFF;
	c->staging = link_long(&answer[4]);
	int was = c->debug;
	debug_look(c);
	c->listening = 1;
	if (c->debug == DEBUG_STOPPED && !c->greeted && !session_greet(c)) return 0;
	if (c->debug != DEBUG_STOPPED) {
		c->stop_kind = NULL;
		return 1;
	}
	if (was == DEBUG_STOPPED && c->stop_kind) return 1;
	/* Where, and with the program's own code back in every breakpoint, as gdb does at each stop. */
	uint32_t values[REG_COUNT];
	if (!registers_read(c, values)) return 0;
	c->stop_pc = values[REG_PC];
	c->stop_kind = c->signal == SIGNAL_TRAP ? "break" : c->signal == SIGNAL_INTERRUPT ? "pause" : "exception";
	c->stop_id = 0;
	c->stop_told = 0;
	for (int i = 0; i < c->points_count; i++) {
		point *p = &c->points[i];
		if (c->signal == SIGNAL_TRAP && p->planted && p->address == c->stop_pc) {
			c->stop_kind = "breakpoint";
			c->stop_id = p->id;
			p->hits++;
		}
		if (p->planted) {
			char text[32], reply[16];
			snprintf(text, sizeof(text), "z0,%lx,2", (unsigned long)p->address);
			if (!packet_raw(c, text, reply, sizeof(reply))) return 0;
			p->planted = 0;
		}
	}
	return 1;
}

static int stub_needed(console *c)
{
	if (!console_look(c)) return 0;
	if (c->debug != DEBUG_NONE) return 1;
	return refuse(c, "the program on the console hasn't started gdb's stub (pc_link_gdb_start(), docs/pc-link.md, section 8): with "
		"no debugger in it, its registers can't be read nor its CPU stopped");
}

static int stop_needed(console *c)
{
	if (!stub_needed(c)) return 0;
	return c->debug == DEBUG_STOPPED ? 1 : refuse(c, "the program is running: pause it first");
}

/* One of gdb's packets, and its answer when reply isn't NULL (the ones that let the program go on have none). */
static int packet_raw(console *c, const char *data, char *reply, size_t room)
{
	uint8_t sum = 0, byte;
	char head = '$', tail[4];
	size_t length = strlen(data);
	for (size_t i = 0; i < length; i++) sum = (uint8_t)(sum + (uint8_t)data[i]);
	snprintf(tail, sizeof(tail), "#%02x", sum);
	for (int i = 0; i < START_TRIES; i++) {
		if (port_write(&head, 1) != 0 || port_write(data, length) != 0 || port_write(tail, 3) != 0
			|| port_read(&byte, 1, c->line.wait_ms) != 1)
			return silent(c, LINK_SILENT);
		if (byte == '+') break;
		if (i == START_TRIES - 1) return refuse(c, "gdb's stub didn't take a packet");
	}
	if (!reply) return 1;
	for (int i = 0; i < START_TRIES; i++) {
		size_t size = 0;
		unsigned value = 0;
		sum = 0;
		do {
			if (port_read(&byte, 1, c->line.wait_ms) != 1) return silent(c, LINK_SILENT);
		} while (byte != '$');
		for (;;) {
			if (port_read(&byte, 1, c->line.wait_ms) != 1) return silent(c, LINK_SILENT);
			if (byte == '#') break;
			sum = (uint8_t)(sum + byte);
			if (size + 1 < room) reply[size++] = (char)byte;
		}
		reply[size] = '\0';
		if (port_read(tail, 2, c->line.wait_ms) != 2) return silent(c, LINK_SILENT);
		tail[2] = '\0';
		value = (unsigned)strtoul(tail, NULL, 16);
		if (port_write(value == sum ? "+" : "-", 1) != 0) return silent(c, LINK_SILENT);
		if (value == sum) return 1;
	}
	return refuse(c, "gdb's stub's answers come damaged");
}

/* One whose answer is OK. */
static int packet_ok(console *c, const char *data, const char *what)
{
	char reply[64];
	if (!packet_raw(c, data, reply, sizeof(reply))) return 0;
	return strcmp(reply, "OK") == 0 ? 1 : refuse(c, "gdb's stub refused %s: %s", what, *reply ? reply : "it doesn't know the packet");
}

static int registers_read(console *c, uint32_t *values)
{
	char reply[REG_COUNT * 8 + 1];
	if (!packet_raw(c, "g", reply, sizeof(reply))) return 0;
	if (strlen(reply) != REG_COUNT * 8) return refuse(c, "gdb's stub's registers have %lu digits", (unsigned long)strlen(reply));
	for (int i = 0; i < REG_COUNT; i++) {
		values[i] = 0;
		for (int k = 0; k < 8; k++) values[i] = values[i] << 4 | hex_digit(reply[i * 8 + k]);
	}
	return 1;
}

static int wait_for_stop(console *c, unsigned wait_ms)
{
	for (unsigned waited = 0; ; waited += POLL_MS) {
		if (!console_look(c)) return 0;
		if (c->debug == DEBUG_STOPPED || waited >= wait_ms) return 1;
		sleep_ms(POLL_MS);
	}
}

static int program_step(console *c)
{
	if (!packet_raw(c, "s", NULL, 0)) return 0;
	c->debug = DEBUG_RUNNING;
	c->stop_kind = NULL;
	if (!wait_for_stop(c, STOP_WAIT_MS)) return 0;
	if (c->debug != DEBUG_STOPPED) return refuse(c, "the instruction hasn't ended in %d ms: a handler it let in may not return", STOP_WAIT_MS);
	c->stop_kind = "step";
	return 1;
}

/* The breakpoints in the code, and on: past the one it stands at first, as its instruction hasn't run. */
static int program_go(console *c)
{
	for (int i = 0; i < c->points_count; i++) {
		if (c->points[i].address == c->stop_pc) {
			if (!program_step(c)) return 0;
			break;
		}
	}
	for (int i = 0; i < c->points_count; i++) {
		char text[32];
		snprintf(text, sizeof(text), "Z0,%lx,2", (unsigned long)c->points[i].address);
		if (!packet_ok(c, text, "a breakpoint")) return 0;
		c->points[i].planted = 1;
	}
	if (!packet_raw(c, "c", NULL, 0)) return 0;
	c->debug = DEBUG_RUNNING;
	c->stop_kind = NULL;
	return 1;
}

static int program_stop(console *c)
{
	const uint8_t stop = STOP_CHARACTER;
	if (!stub_needed(c)) return 0;
	if (c->debug == DEBUG_STOPPED) return 1;
	if (port_write(&stop, 1) != 0) return silent(c, LINK_SILENT);
	if (!wait_for_stop(c, c->line.wait_ms)) return 0;
	return c->debug == DEBUG_STOPPED ? 1 : refuse(c, "the program didn't stop: it may have the CPU's interrupts masked");
}

/* ---- the program's file ---- */

typedef struct {
	uint8_t *bytes;
	size_t size;
} elf_file;

static uint32_t half(const uint8_t *at) { return (uint32_t)at[0] << 8 | at[1]; }

#define ELF_HEADER 52
#define ELF_SECTION 40
#define ELF_SEGMENT 32
#define ELF_SYMBOL 16

static const uint8_t *elf_table(const elf_file *f, uint32_t offset_at, uint32_t size_at, uint32_t count_at, uint32_t least, uint32_t *count)
{
	uint32_t offset = link_long(&f->bytes[offset_at]), size = half(&f->bytes[size_at]);
	*count = half(&f->bytes[count_at]);
	if (size != least || offset > f->size || (uint64_t)*count * size > f->size - offset) *count = 0;
	return &f->bytes[offset];
}

static int suffix_is(const char *path, const char *suffix)
{
	size_t n = strlen(path), k = strlen(suffix);
	if (n < k) return 0;
	for (size_t i = 0; i < k; i++)
		if (tolower((unsigned char)path[n - k + i]) != suffix[i]) return 0;
	return 1;
}

/* A file the caller names: its path inside the folder, malloc'd, or NULL with the reason said. */
static char *file_get(console *c, const char *path)
{
	const char *why;
	if (!c->files) {
		refuse(c, "no files: janus wasn't started in a project's folder, and --files <folder> wasn't given");
		return NULL;
	}
	char *out = path_within(c->files, path, &why);
	if (!out) refuse(c, "%s isn't taken: %s. A file has to be inside %s", path, why, c->files);
	return out;
}

/* One to read: what is inside the folder and is a file (a pipe or a device would never end). */
static uint8_t *file_read(console *c, const char *path, size_t *size)
{
	char *in = file_get(c, path);
	uint8_t *data = in && path_type(in) == 'f' ? read_file(in, size) : NULL;
	if (in && !data) refuse(c, "can't read %s", in);
	free(in);
	return data;
}

static int elf_read(console *c, const char *path, elf_file *f)
{
	if (!suffix_is(path, ".elf")) return refuse(c, "%s isn't an .elf", path);
	f->bytes = file_read(c, path, &f->size);
	if (!f->bytes) return 0;
	/* 32 bits, high byte first, an SH's. */
	if (f->size < ELF_HEADER || memcmp(f->bytes, "\177ELF\1\2", 6) != 0 || half(&f->bytes[18]) != 42) {
		free(f->bytes);
		f->bytes = NULL;
		return refuse(c, "%s isn't an SH-2 program's ELF", path);
	}
	return 1;
}

/* What the ELF puts in memory, in one piece from its lowest address: malloc'd, or NULL. */
static uint8_t *elf_binary(const elf_file *f, uint32_t *address, uint32_t *size)
{
	uint32_t count, start = 0xFFFFFFFF, end = 0;
	const uint8_t *segments = elf_table(f, 28, 42, 44, ELF_SEGMENT, &count);
	for (int pass = 0; ; pass++) {
		uint8_t *out = pass ? (uint8_t *)calloc(1, end - start) : NULL;
		if (pass && !out) return NULL;
		for (uint32_t i = 0; i < count; i++) {
			const uint8_t *s = &segments[i * ELF_SEGMENT];
			uint32_t offset = link_long(&s[4]), at = link_long(&s[12]) & ~PARTITION_MASK, bytes = link_long(&s[16]);
			/* PT_LOAD, and with bytes: .bss is the program's own to clear. */
			if (link_long(s) != 1 || bytes == 0) continue;
			if (offset > f->size || bytes > f->size - offset) { free(out); return NULL; }
			if (pass) memcpy(&out[at - start], &f->bytes[offset], bytes);
			if (at < start) start = at;
			if (at + bytes > end) end = at + bytes;
		}
		if (end <= start || end - start > 0x00100000) { free(out); return NULL; }
		if (pass) {
			*address = start;
			*size = end - start;
			return out;
		}
	}
}

/* Its name in the ELF, or NULL. */
static const char *elf_symbol(const elf_file *f, const char *name, uint32_t *address, uint32_t *size)
{
	uint32_t count;
	const uint8_t *sections = elf_table(f, 32, 46, 48, ELF_SECTION, &count);
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *s = &sections[i * ELF_SECTION];
		uint32_t offset = link_long(&s[16]), bytes = link_long(&s[20]), link = link_long(&s[24]);
		if (link_long(&s[4]) != 2 || link >= count || offset > f->size || bytes > f->size - offset) continue;	/* SHT_SYMTAB */
		const uint8_t *strings = &sections[link * ELF_SECTION];
		uint32_t text = link_long(&strings[16]), text_size = link_long(&strings[20]);
		if (text > f->size || text_size > f->size - text) continue;
		for (uint32_t at = 0; at + ELF_SYMBOL <= bytes; at += ELF_SYMBOL) {
			const uint8_t *symbol = &f->bytes[offset + at];
			uint32_t where = link_long(symbol);
			if (where >= text_size || half(&symbol[14]) == 0) continue;	/* undefined */
			const char *is = (const char *)&f->bytes[text + where];
			size_t room = text_size - where;
			/* As C writes it, or with the underscore nm shows. read_file ends the file with a 0. */
			if (!memchr(is, 0, room)) continue;
			if (strcmp(is, name) != 0 && !(is[0] == '_' && strcmp(&is[1], name) == 0)) continue;
			*address = link_long(&symbol[4]);
			*size = link_long(&symbol[8]);
			return is;
		}
	}
	return NULL;
}

static int memory_read(console *c, uint32_t address, uint8_t *data, uint32_t size);

/* Whether the ELF is the program that runs: pieces of its code, which nothing writes, against the console's memory, and
   what is at address when that is code. */
static int elf_matches(console *c, const elf_file *f, const char *path, uint32_t address)
{
	enum { PIECES = 4, BYTES = 32 };
	uint32_t count, looked = 0;
	const uint8_t *sections = elf_table(f, 32, 46, 48, ELF_SECTION, &count);
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *s = &sections[i * ELF_SECTION];
		uint32_t at = link_long(&s[12]) & ~PARTITION_MASK, offset = link_long(&s[16]), bytes = link_long(&s[20]);
		/* SHT_PROGBITS, and executable (SHF_EXECINSTR). */
		if (link_long(&s[4]) != 1 || (link_long(&s[8]) & 4) == 0 || bytes < BYTES || offset > f->size || bytes > f->size - offset) continue;
		int here = (address & ~PARTITION_MASK) >= at && (address & ~PARTITION_MASK) - at <= bytes - BYTES;
		for (uint32_t k = 0; k < PIECES + (uint32_t)here; k++) {
			uint32_t from = (uint32_t)((uint64_t)(bytes - BYTES) * k / (PIECES - 1)) & ~3u;
			if (k == PIECES) from = (address & ~PARTITION_MASK) - at;
			uint8_t there[BYTES];
			if (!memory_read(c, at + from, there, BYTES)) return 0;
			if (memcmp(there, &f->bytes[offset + from], BYTES) != 0)
				return refuse(c, "%s isn't the program on the console: its code differs at %08lX", path, (unsigned long)(at + from));
			looked++;
		}
	}
	return looked ? 1 : refuse(c, "%s has no code to compare with the console's", path);
}

/* `symbol` in `elf`, or in the ELF load sent. */
static int symbol_find(console *c, const cJSON *args, const char *name, uint32_t *address, uint32_t *size)
{
	const cJSON *given = cJSON_GetObjectItemCaseSensitive(args, "elf");
	const char *path = cJSON_IsString(given) ? given->valuestring : c->elf;
	elf_file f;
	if (!path) return refuse(c, "no ELF: load sent none, so `elf` names the ELF of the program on the console");
	if (!elf_read(c, path, &f)) return 0;
	const char *is = elf_symbol(&f, name, address, size);
	int found = is ? elf_matches(c, &f, path, *address) : refuse(c, "%s has no symbol %s", path, name);
	if (is) snprintf(c->symbol, sizeof(c->symbol), "%s", is);
	free(f.bytes);
	return found;
}

/* ---- memory ---- */

/* The region that holds all of it, or NULL with what is there said. */
static const region *region_get(console *c, uint32_t address, uint32_t size)
{
	uint32_t partition = address & PARTITION_MASK, at = address & ~PARTITION_MASK;
	int plain = partition == 0 || partition == PARTITION_THROUGH;
	for (size_t i = 0; plain && i < REGIONS_COUNT; i++) {
		const region *r = &REGIONS[i];
		if (at >= r->start && at - r->start < r->size && size <= r->size - (at - r->start)) return r;
	}
	uint32_t device = partition == PARTITION_THROUGH ? at : address;
	for (size_t i = 0; i < sizeof(DEVICES) / sizeof(DEVICES[0]); i++) {
		if (device >= DEVICES[i].start && device <= DEVICES[i].end) {
			refuse(c, "%08lX is refused on a real console: %s", (unsigned long)address, DEVICES[i].what);
			return NULL;
		}
	}
	refuse(c, "%08lX to %08lX isn't in one of the memories the link reads (memory_map lists them)", (unsigned long)address,
		(unsigned long)(address + size - 1));
	return NULL;
}

static int memory_read(console *c, uint32_t address, uint8_t *data, uint32_t size)
{
	/* The colour RAM and the frame buffer go by words. */
	uint32_t at = address & ~PARTITION_MASK;
	const region *r = region_get(c, address, size);
	if (!r) return 0;
	uint32_t before = at & 1, whole = (before + size + 1) & ~1u;
	uint8_t *all = (uint8_t *)malloc(whole);
	if (!all) return refuse(c, "no memory");
	int good = 1;
	for (uint32_t done = 0; good && done < whole; done += PIECE) {
		uint32_t piece = whole - done < PIECE ? whole - done : PIECE;
		int status = LINK_SILENT;
		for (int i = 0; i < 2 && status != LINK_OK; i++) {
			if (i > 0) port_drain();
			status = link_read(&c->line, at - before + done, &all[done], piece);
		}
		/* The log's buffer holds less than a long transfer lasts. */
		good = status == LINK_OK ? log_take(c) : silent(c, status);
	}
	memcpy(data, &all[before], size);
	free(all);
	return good;
}

/* gdb's stub writes the program's own memory, which the server doesn't. */
static int stub_write(console *c, uint32_t address, const uint8_t *data, uint32_t size)
{
	char text[32 + 2 * PACKET_DATA];
	for (uint32_t done = 0; done < size; done += PACKET_DATA) {
		uint32_t piece = size - done < PACKET_DATA ? size - done : PACKET_DATA;
		int at = snprintf(text, 32, "M%lx,%lx:", (unsigned long)(address + done), (unsigned long)piece);
		for (uint32_t i = 0; i < piece; i++) at += snprintf(&text[at], 3, "%02x", data[done + i]);
		if (!packet_ok(c, text, "a write")) return 0;
	}
	return 1;
}

static int memory_write(console *c, uint32_t address, const uint8_t *data, uint32_t size)
{
	const region *r = region_get(c, address, size);
	if (!r) return 0;
	if (!r->writable) return refuse(c, "%s isn't written over the link: the program's own code writes it", r->name);
	for (uint32_t done = 0; done < size; done += PIECE) {
		uint32_t piece = size - done < PIECE ? size - done : PIECE;
		int status = link_send(&c->line, LINK_UPLOAD, address + done, &data[done], piece, 0);
		if (status == LINK_STATUS_ADDRESS && c->debug == DEBUG_STOPPED && (r->start == HWRAM_START || r->start == 0x00200000)) {
			if (!stub_write(c, (address & ~PARTITION_MASK) + done, &data[done], piece)) return 0;
		} else if (status == LINK_STATUS_ADDRESS) {
			return refuse(c, "%08lX: the server doesn't write over the running program, its heap and its stacks, nor over what the "
				"program gave the link. With gdb's stub started, pause first and it is written", (unsigned long)(address + done));
		} else if (status != LINK_OK) {
			return status < 0 ? silent(c, status) : refuse(c, "%s", link_status_text(status));
		}
		if (!log_take(c)) return 0;
	}
	return 1;
}

/* ---- the tools ---- */

/* A field of the disc's header, which the boot ROM leaves at 06002000H with the rest of IP.BIN, without its spaces. */
static void header_add(cJSON *disc, const char *name, const uint8_t *head, size_t at, size_t size)
{
	char text[113];
	memcpy(text, &head[at], size);
	text[size] = '\0';
	while (size > 0 && (text[size - 1] == ' ' || !isprint((unsigned char)text[size - 1]))) text[--size] = '\0';
	for (size_t i = 0; i < size; i++) if (!isprint((unsigned char)text[i])) text[i] = '?';
	cJSON_AddStringToObject(disc, name, text);
}

static cJSON *status_object(console *c)
{
	uint8_t head[0xD0];
	cJSON *o = cJSON_CreateObject(), *disc = NULL, *stop, *line;
	int stopped = c->debug == DEBUG_STOPPED;
	cJSON_AddBoolToObject(o, "loaded", c->listening);
	cJSON_AddBoolToObject(o, "paused", stopped);
	cJSON_AddNullToObject(o, "frame");
	if (c->listening && memory_read(c, HWRAM_START + 0x2000, head, sizeof(head)) && memcmp(head, "SEGA SEGASATURN ", 16) == 0) {
		disc = cJSON_AddObjectToObject(o, "disc");
		header_add(disc, "title", head, 0x60, 0x70);
		header_add(disc, "product", head, 0x20, 10);
	} else {
		cJSON_AddNullToObject(o, "disc");
	}
	cJSON_AddNumberToObject(o, "writes", (double)c->writes);
	cJSON_AddStringToObject(o, "fault", stopped && strcmp(c->stop_kind, "exception") == 0 ? "an exception stopped the program" : "");
	cJSON_AddBoolToObject(o, "in_frame", stopped);
	c->stop_told = stopped;
	if (stopped) {
		stop = cJSON_AddObjectToObject(o, "stop");
		cJSON_AddStringToObject(stop, "kind", c->stop_kind);
		cJSON_AddBoolToObject(stop, "in_frame", 1);
		cJSON_AddStringToObject(stop, "processor", "master");
		add_hex(stop, "pc", c->stop_pc);
		if (c->stop_id) cJSON_AddNumberToObject(stop, "id", c->stop_id);
		else cJSON_AddNumberToObject(stop, "signal", c->signal);
	} else {
		cJSON_AddNullToObject(o, "stop");
	}
	line = cJSON_AddObjectToObject(o, "console");
	cJSON_AddStringToObject(line, "port", c->port);
	cJSON_AddNumberToObject(line, "speed", (double)c->line.speed);
	cJSON_AddBoolToObject(line, "gdb_stub", c->debug != DEBUG_NONE);
	cJSON_AddNumberToObject(line, "assets", c->assets);
	cJSON_AddNumberToObject(line, "staging", c->staging);
	return o;
}

static cJSON *tool_status(console *c, const cJSON *args)
{
	(void)args;
	return console_look(c) ? status_object(c) : NULL;
}

/* A disc's program is the ELF its build left beside it. */
static char *beside(const char *path, const char *suffix)
{
	const char *dot = strrchr(path, '.');
	size_t length = dot ? (size_t)(dot - path) : strlen(path);
	char *out = (char *)malloc(length + strlen(suffix) + 1);
	if (!out) return NULL;
	memcpy(out, path, length);
	strcpy(&out[length], suffix);
	return out;
}

static cJSON *tool_load(console *c, const cJSON *args)
{
	const cJSON *disc = cJSON_GetObjectItemCaseSensitive(args, "disc"), *at = cJSON_GetObjectItemCaseSensitive(args, "address");
	static const char *const NOT_HERE[] = { "bios", "ip", "cart", "cdblock_firmware", "dsp_ring_notices", "record_writes" };
	uint32_t address = PROGRAM_START, size = 0;
	uint8_t *program = NULL;
	char *elf = NULL;
	for (size_t i = 0; i < sizeof(NOT_HERE) / sizeof(NOT_HERE[0]); i++) {
		if (cJSON_GetObjectItemCaseSensitive(args, NOT_HERE[i])) { refuse(c, "%s is the emulator's: a console has its own", NOT_HERE[i]); return NULL; }
	}
	if (!cJSON_IsString(disc)) {
		refuse(c, "disc: the program to run on the console, an ELF, a bare binary, or a .cue with its ELF beside it");
		return NULL;
	}
	if (at && !address_get(c, at, &address)) return NULL;
	int is_disc = suffix_is(disc->valuestring, ".cue") || suffix_is(disc->valuestring, ".iso"), is_elf = suffix_is(disc->valuestring, ".elf");
	if (!is_disc && !is_elf && !suffix_is(disc->valuestring, ".bin")) {
		refuse(c, "%s: the program is an .elf, a .cue or .iso with its .elf beside it, or a bare .bin", disc->valuestring);
		return NULL;
	}
	if (is_disc || is_elf) {
		elf_file f;
		elf = is_disc ? beside(disc->valuestring, ".elf") : str_dup(disc->valuestring);
		if (!elf || !elf_read(c, elf, &f)) goto fail;
		program = elf_binary(&f, &address, &size);
		free(f.bytes);
		if (!program) { refuse(c, "%s puts nothing in memory, or its headers are wrong", elf); goto fail; }
	} else {
		size_t bytes = 0;
		program = file_read(c, disc->valuestring, &bytes);
		if (!program) goto fail;
		if (bytes == 0 || bytes > 0x00100000) { refuse(c, "%s is no program: it has %lu bytes", disc->valuestring, (unsigned long)bytes); goto fail; }
		size = (uint32_t)bytes;
	}
	if (!console_look(c)) goto fail;
	int status = link_send(&c->line, LINK_EXECUTE, address, program, size, 0);
	if (status == LINK_STATUS_ROOM) {
		refuse(c, "the program has %lu bytes and the one on the console stages %lu: pc_link_config_t's staging says how many",
			(unsigned long)size, (unsigned long)c->staging);
		goto fail;
	}
	if (status != LINK_OK) {
		if (status < 0) silent(c, status);
		else refuse(c, "the console refused the program: %s", link_status_text(status));
		goto fail;
	}
	free(program);
	free(c->elf);
	c->elf = elf;
	c->points_count = 0;
	c->debug = DEBUG_NONE;
	c->line.log_at = 0;
	c->partial_size = 0;
	/* Its server opens some frames later, if it has one. */
	for (int i = 0; i < START_TRIES; i++) {
		sleep_ms(500);
		port_drain();
		if (console_look(c)) {
			cJSON *o = status_object(c);
			cJSON_AddStringToObject(o, "note", "sent over the link and running: it reads its files from the disc in the drive, which is the one that was there");
			return o;
		}
	}
	refuse(c, "the program was sent and started, and it doesn't answer: it may have no PC link, or open it at another rate than %lu%s", c->line.speed, link_speed_note(c->line.speed));
	return NULL;
fail:
	free(program);
	free(elf);
	return NULL;
}

static cJSON *tool_memory_map(console *c, const cJSON *args)
{
	(void)c;
	(void)args;
	cJSON *o = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(o, "regions");
	for (size_t i = 0; i < REGIONS_COUNT; i++) {
		cJSON *r = cJSON_CreateObject();
		cJSON_AddStringToObject(r, "name", REGIONS[i].name);
		add_hex(r, "start", REGIONS[i].start);
		cJSON_AddNumberToObject(r, "size", REGIONS[i].size);
		cJSON_AddBoolToObject(r, "writable", REGIONS[i].writable);
		cJSON_AddBoolToObject(r, "registers", 0);
		cJSON_AddBoolToObject(r, "perCpu", 0);
		cJSON_AddItemToArray(list, r);
	}
	return o;
}

static cJSON *tool_read_memory(console *c, const cJSON *args)
{
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(args, "address"), *symbol = cJSON_GetObjectItemCaseSensitive(args, "symbol");
	const cJSON *length = cJSON_GetObjectItemCaseSensitive(args, "length");
	uint32_t address = 0, size = 0;
	if (!at == !symbol) { refuse(c, "give address or symbol, one of them"); return NULL; }
	if (!length && !symbol) { refuse(c, "missing length"); return NULL; }
	if (at && !address_get(c, at, &address)) return NULL;
	if (length && !count_get(c, length, "length", 1, READ_MAX, &size)) return NULL;
	/* Refused before anything goes on the line. */
	if (at && !region_get(c, address, size)) return NULL;
	if (!console_look(c)) return NULL;
	if (symbol) {
		uint32_t bytes = 0;
		if (!cJSON_IsString(symbol)) { refuse(c, "symbol must be a name"); return NULL; }
		if (!symbol_find(c, args, symbol->valuestring, &address, &bytes)) return NULL;
		if (!length) size = bytes;
		if (size == 0 || size > READ_MAX) { refuse(c, "%s has %lu bytes in the ELF: give a length", symbol->valuestring, (unsigned long)size); return NULL; }
	}
	uint8_t *data = (uint8_t *)malloc(size);
	char *hex = (char *)malloc(2 * (size_t)size + 1);
	cJSON *o = NULL;
	if (data && hex && memory_read(c, address, data, size)) {
		for (uint32_t i = 0; i < size; i++) snprintf(&hex[2 * i], 3, "%02x", data[i]);
		o = cJSON_CreateObject();
		add_hex(o, "address", address);
		cJSON_AddNumberToObject(o, "length", size);
		cJSON_AddNullToObject(o, "frame");
		cJSON_AddStringToObject(o, "hex", hex);
		if (symbol) cJSON_AddStringToObject(o, "symbol", c->symbol);
	}
	free(data);
	free(hex);
	return o;
}

static cJSON *tool_write_memory(console *c, const cJSON *args)
{
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(args, "address"), *hex = cJSON_GetObjectItemCaseSensitive(args, "hex");
	uint32_t address = 0;
	if (!at) { refuse(c, "missing address"); return NULL; }
	if (!cJSON_IsString(hex)) { refuse(c, "missing hex"); return NULL; }
	if (!address_get(c, at, &address)) return NULL;
	size_t digits = strlen(hex->valuestring);
	if (digits < 2 || digits % 2 != 0 || digits > 2 * (size_t)READ_MAX) {
		refuse(c, "hex must be an even count of digits, 2 to %u", 2 * READ_MAX);
		return NULL;
	}
	uint8_t *data = (uint8_t *)malloc(digits / 2);
	if (!data) { refuse(c, "no memory"); return NULL; }
	int good = 1;
	for (size_t i = 0; i < digits; i++) {
		char d = hex->valuestring[i];
		if (!isxdigit((unsigned char)d)) { good = refuse(c, "hex contains a non-hex digit"); break; }
		data[i / 2] = (uint8_t)(i % 2 ? data[i / 2] | hex_digit(d) : hex_digit(d) << 4);
	}
	good = good && region_get(c, address, (uint32_t)(digits / 2)) && console_look(c) && memory_write(c, address, data, (uint32_t)(digits / 2));
	free(data);
	if (!good) return NULL;
	c->writes++;
	cJSON *o = cJSON_CreateObject();
	add_hex(o, "address", address);
	cJSON_AddNumberToObject(o, "length", (double)(digits / 2));
	cJSON_AddNumberToObject(o, "writes", (double)c->writes);
	cJSON_AddStringToObject(o, "note", "written past the cache: a CPU that has the line in its cache reads the old bytes until it is purged");
	return o;
}

static cJSON *master_object(console *c)
{
	uint32_t values[REG_COUNT];
	if (!registers_read(c, values)) return NULL;
	cJSON *o = cJSON_CreateObject(), *master = cJSON_AddObjectToObject(o, "master"), *r = cJSON_AddArrayToObject(master, "r");
	for (int i = 0; i < REG_PC; i++) {
		char text[9];
		snprintf(text, sizeof(text), "%08lX", (unsigned long)values[i]);
		cJSON_AddItemToArray(r, cJSON_CreateString(text));
	}
	/* The emulator's order. */
	static const int ORDER[] = { REG_PC, REG_PR, REG_GBR, REG_VBR, REG_SR, REG_MACH, REG_MACL };
	for (size_t i = 0; i < sizeof(ORDER) / sizeof(ORDER[0]); i++) add_hex(master, REGISTERS[ORDER[i]], values[ORDER[i]]);
	cJSON_AddNullToObject(master, "cycles");
	cJSON_AddBoolToObject(master, "running", 1);
	cJSON_AddNullToObject(master, "halted");
	cJSON_AddNullToObject(master, "sleeping");
	return o;
}

static int master_only(console *c, const cJSON *args, int both)
{
	const cJSON *cpu = cJSON_GetObjectItemCaseSensitive(args, "cpu");
	if (!cpu || cpu_is(args, "master") || (both && cpu_is(args, "both"))) return 1;
	return refuse(c, "gdb's stub runs on the master SH-2 alone: the slave, the 68000 and the SCU's DSP can't be stopped or read from here");
}

static cJSON *tool_registers(console *c, const cJSON *args)
{
	if (!master_only(c, args, 1) || !stop_needed(c)) return NULL;
	cJSON *o = master_object(c);
	if (o && !cpu_is(args, "master")) {
		cJSON_AddNullToObject(o, "slave");
		cJSON_AddStringToObject(o, "note", "the slave isn't stopped, and its registers can't be read from here");
	}
	return o;
}

static cJSON *tool_write_register(console *c, const cJSON *args)
{
	const cJSON *name = cJSON_GetObjectItemCaseSensitive(args, "register"), *value = cJSON_GetObjectItemCaseSensitive(args, "value");
	uint32_t number = 0;
	int index = -1;
	char text[32];
	if (!master_only(c, args, 0)) return NULL;
	if (cJSON_IsNumber(name) && name->valuedouble >= 0 && name->valuedouble < REG_COUNT) index = (int)name->valuedouble;
	for (int i = 0; cJSON_IsString(name) && i < REG_COUNT; i++) {
		const char *a = REGISTERS[i], *b = name->valuestring;
		while (*a && *a == tolower((unsigned char)*b)) { a++; b++; }
		if (!*a && !*b) index = i;
	}
	if (index < 0) { refuse(c, "register: r0 to r15, pc, pr, gbr, vbr, mach, macl or sr"); return NULL; }
	if (!cJSON_IsString(value) || !hex_number(value->valuestring, &number)) { refuse(c, "value: hex, up to 8 digits"); return NULL; }
	if (index == REG_PC && (number & 1)) { refuse(c, "an odd PC is an address error"); return NULL; }
	/* T, S, I3 to I0, Q and M (SH7604 hardware manual, figure 2.2): the CPU has no place for the rest. */
	if (index == REG_SR && (number & ~0x3F3u)) { refuse(c, "SR has no bits in %08lX", (unsigned long)(number & ~0x3F3u)); return NULL; }
	if (!stop_needed(c)) return NULL;
	snprintf(text, sizeof(text), "P%x=%08lx", index, (unsigned long)number);
	if (!packet_ok(c, text, "a register")) return NULL;
	if (index == REG_PC) c->stop_pc = number;
	return master_object(c);
}

static void points_add(console *c, cJSON *o)
{
	cJSON *list = cJSON_AddArrayToObject(o, "breakpoints");
	for (int i = 0; i < c->points_count; i++) {
		cJSON *p = cJSON_CreateObject();
		cJSON_AddNumberToObject(p, "id", c->points[i].id);
		cJSON_AddStringToObject(p, "cpu", "master");
		add_hex(p, "address", c->points[i].address);
		cJSON_AddNumberToObject(p, "hits", (double)c->points[i].hits);
		cJSON_AddItemToArray(list, p);
	}
	cJSON_AddArrayToObject(o, "watchpoints");
}

static cJSON *tool_list_points(console *c, const cJSON *args)
{
	(void)args;
	/* A stop since the last call counts its hit. */
	if (c->points_count && !console_look(c)) return NULL;
	cJSON *o = cJSON_CreateObject();
	points_add(c, o);
	return o;
}

/* With the program running, it is stopped for as long as the list takes to change. */
static int points_change(console *c, int was_running)
{
	return was_running ? program_go(c) : 1;
}

static cJSON *tool_add_breakpoint(console *c, const cJSON *args)
{
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(args, "address"), *symbol = cJSON_GetObjectItemCaseSensitive(args, "symbol");
	uint32_t address = 0, size;
	if (!master_only(c, args, 0)) return NULL;
	if (cJSON_GetObjectItemCaseSensitive(args, "line")) {
		refuse(c, "a line isn't looked up here: sh2eb-elf-addr2line or gdb's info line give its address");
		return NULL;
	}
	if (!at == !symbol) { refuse(c, "give address or symbol, one of them"); return NULL; }
	if (at && !address_get(c, at, &address)) return NULL;
	if (!stub_needed(c)) return NULL;
	if (symbol && (!cJSON_IsString(symbol) || !symbol_find(c, args, symbol->valuestring, &address, &size))) return NULL;
	address &= ~PARTITION_MASK;
	const region *r = region_get(c, address, 2);
	if (!r) return NULL;
	if ((address & 1) || (r->start != HWRAM_START && r->start != 0x00200000)) {
		refuse(c, "a breakpoint is a TRAPA written over an instruction: it goes at an even address of work RAM");
		return NULL;
	}
	for (int i = 0; i < c->points_count; i++) {
		if (c->points[i].address == address) { refuse(c, "breakpoint %d is there already", c->points[i].id); return NULL; }
	}
	if (c->points_count == POINTS_MAX) { refuse(c, "gdb's stub holds %d breakpoints", POINTS_MAX); return NULL; }
	int running = c->debug == DEBUG_RUNNING;
	if (!program_stop(c)) return NULL;
	point *p = &c->points[c->points_count++];
	memset(p, 0, sizeof(*p));
	p->id = ++c->next_id;
	p->address = address;
	if (!points_change(c, running)) return NULL;
	cJSON *o = cJSON_CreateObject();
	cJSON_AddNumberToObject(o, "id", p->id);
	add_hex(o, "address", address);
	if (symbol) cJSON_AddStringToObject(o, "symbol", c->symbol);
	return o;
}

static cJSON *tool_remove_point(console *c, const cJSON *args)
{
	uint32_t id;
	if (!count_get(c, cJSON_GetObjectItemCaseSensitive(args, "id"), "id", 1, 0x7FFFFFFF, &id)) return NULL;
	int found = 0;
	while (found < c->points_count && c->points[found].id != (int)id) found++;
	if (found == c->points_count) { refuse(c, "no point %lu", (unsigned long)id); return NULL; }
	if (!stub_needed(c)) return NULL;
	int running = c->debug == DEBUG_RUNNING;
	if (!program_stop(c)) return NULL;
	memmove(&c->points[found], &c->points[found + 1], (size_t)(--c->points_count - found) * sizeof(point));
	if (!points_change(c, running)) return NULL;
	return tool_list_points(c, args);
}

static cJSON *tool_step(console *c, const cJSON *args)
{
	const cJSON *what = cJSON_GetObjectItemCaseSensitive(args, "what");
	if (!cJSON_IsString(what) || strcmp(what->valuestring, "master") != 0) {
		refuse(c, "what: master, one instruction of it: a real console isn't stopped at a frame, at a line, or in another processor");
		return NULL;
	}
	return stop_needed(c) && program_step(c) ? status_object(c) : NULL;
}

static cJSON *tool_resume(console *c, const cJSON *args)
{
	(void)args;
	if (!stub_needed(c)) return NULL;
	/* A breakpoint hit since the last call is told, and not gone past. */
	if (c->debug == DEBUG_STOPPED && c->stop_told && (!program_go(c) || !console_look(c))) return NULL;
	return status_object(c);
}

static cJSON *tool_pause(console *c, const cJSON *args)
{
	(void)args;
	return program_stop(c) ? status_object(c) : NULL;
}

static cJSON *tool_log(console *c, const cJSON *args)
{
	const cJSON *after = cJSON_GetObjectItemCaseSensitive(args, "after"), *source = cJSON_GetObjectItemCaseSensitive(args, "source");
	uint32_t last = 0;
	if (after && !count_get(c, after, "after", 0, 0xFFFFFFFF, &last)) return NULL;
	if (source && !cJSON_IsString(source)) { refuse(c, "source must be a string"); return NULL; }
	if (!console_look(c) || !log_take(c)) return NULL;
	int wanted = !source || strcmp(source->valuestring, "sci master") == 0;
	cJSON *o = cJSON_CreateObject(), *lines;
	unsigned long first = c->lines_count > LOG_LINES_MAX ? c->lines_count - LOG_LINES_MAX : 0;
	if (last > first) first = last;
	cJSON_AddNumberToObject(o, "last", (double)(c->lines_count > last ? c->lines_count : last));
	lines = cJSON_AddArrayToObject(o, "lines");
	for (unsigned long i = first; wanted && i < c->lines_count; i++) {
		const char *text = c->lines[i % LOG_LINES_MAX];
		cJSON *one = cJSON_CreateObject();
		cJSON_AddNumberToObject(one, "line", (double)(i + 1));
		cJSON_AddNullToObject(one, "frame");
		cJSON_AddStringToObject(one, "level", "info");
		cJSON_AddStringToObject(one, "source", "sci master");
		cJSON_AddStringToObject(one, "text", text ? text : "");
		cJSON_AddItemToArray(lines, one);
	}
	return o;
}

/* ---- the picture ---- */

/* 45H: the program stands in its pc_link_poll() while hold is 1. held says whether it does already, and registers where its
   copy of the VDP2's registers is. */
static int picture_ask(console *c, int hold, int *held, uint32_t *registers)
{
	uint8_t answer[LINK_ANSWER_MAX];
	int size = link_ask(&c->line, LINK_PICTURE, (uint32_t)hold, answer);
	if (size != 5) {
		silent(c, size < 0 ? size : LINK_DAMAGED);
		return refuse(c, "the program doesn't answer the picture's command (45H): its Janus is older than this janus, or a "
			"character was lost on the line");
	}
	*held = answer[0];
	*registers = link_long(&answer[1]);
	return 1;
}

/* The program standing still between two of its frames, so what is read next is one picture. A program gdb's stub has
   stopped stands already. */
static int picture_hold(console *c, uint32_t *registers)
{
	int running = c->debug != DEBUG_STOPPED, held = 0;
	for (unsigned waited = 0; ; waited += POLL_MS) {
		if (!picture_ask(c, running, &held, registers)) return 0;
		if (!running || held) return 1;
		if (waited >= STOP_WAIT_MS) break;
		sleep_ms(POLL_MS);
	}
	picture_ask(c, 0, &held, registers);
	return refuse(c, "the program didn't come to pc_link_poll() in %d ms, where it stands while its picture is read", STOP_WAIT_MS);
}

static int picture_memory(void *context, uint32_t address, uint8_t *data, uint32_t size)
{
	return memory_read((console *)context, address, data, size);
}

/* The frame composed from what the line reads (#1090): RGBA, or NULL with the reason said. */
static uint8_t *picture_take(console *c, int *width, int *height)
{
	uint8_t regs[PICTURE_REGS_BYTES], *rgba = NULL;
	uint32_t registers = 0;
	int held;
	if (!picture_hold(c, &registers)) return NULL;
	if (!registers) {
		refuse(c, "the program doesn't say where its copy of the VDP2's registers is");
	} else if (memory_read(c, registers, regs, sizeof(regs))) {
		char why[sizeof(c->error)];
		if (picture_compose(regs, picture_memory, c, &rgba, width, height, why, sizeof(why)) == 0) refuse(c, "%s", why);
	}
	if (c->debug != DEBUG_STOPPED) {
		/* Should this be lost, the program goes on by itself after some seconds of quiet. */
		char said[sizeof(c->error)];
		memcpy(said, c->error, sizeof(said));
		picture_ask(c, 0, &held, &registers);
		memcpy(c->error, said, sizeof(said));
	}
	return rgba;
}

static char *base64(const uint8_t *data, size_t size)
{
	static const char DIGITS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char *text = (char *)malloc((size + 2) / 3 * 4 + 1), *at = text;
	if (!text) return NULL;
	for (size_t i = 0; i < size; i += 3) {
		uint32_t three = (uint32_t)data[i] << 16 | (i + 1 < size ? (uint32_t)data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
		*at++ = DIGITS[three >> 18];
		*at++ = DIGITS[three >> 12 & 63];
		*at++ = i + 1 < size ? DIGITS[three >> 6 & 63] : '=';
		*at++ = i + 2 < size ? DIGITS[three & 63] : '=';
	}
	*at = '\0';
	return text;
}

/* A tool's whole answer: the PNG as an image, then what it is, as the emulator's screenshot answers. */
static cJSON *picture_answer(console *c, const char *out)
{
	int width, height;
	uint8_t *rgba = picture_take(c, &width, &height);
	if (!rgba) return NULL;
	size_t size = 0;
	uint8_t *png = fc_encode_png(width, height, rgba, &size);
	char *text = png ? base64(png, size) : NULL;
	cJSON *result = NULL;
	int written = text && out ? write_new_file(out, png, size) : 0;
	if (!text) {
		refuse(c, "no memory");
	} else if (written != 0) {
		refuse(c, written > 0 ? "%s is there already" : "can't write %s", out);
	} else {
		uint32_t hash = 2166136261u;
		for (size_t i = 0; i < (size_t)width * height * 4; i++) hash = (hash ^ rgba[i]) * 16777619u;
		cJSON *info = cJSON_CreateObject();
		cJSON_AddNumberToObject(info, "width", width);
		cJSON_AddNumberToObject(info, "height", height);
		cJSON_AddNullToObject(info, "frame");
		cJSON_AddBoolToObject(info, "composed", 1);
		/* FNV-1a, 32 bits, of the RGBA: the emulator's frame hashes. */
		add_hex(info, "fnv1a", hash);
		if (out) cJSON_AddStringToObject(info, "file", out);
		cJSON_AddStringToObject(info, "note", c->debug == DEBUG_STOPPED
			? "composed on the PC from the memories and the program's copy of the VDP2's registers, with the program stopped by the "
				"debugger: it may be between two frames, with what a vdp2_sync() hadn't sent yet"
			: "composed on the PC from the memories and the program's copy of the VDP2's registers, the program standing in "
				"pc_link_poll() meanwhile: not the television's picture");
		result = object_answer(info);
		cJSON *image = cJSON_CreateObject(), *content = cJSON_GetObjectItemCaseSensitive(result, "content");
		cJSON_AddStringToObject(image, "type", "image");
		cJSON_AddStringToObject(image, "data", text);
		cJSON_AddStringToObject(image, "mimeType", "image/png");
		cJSON_InsertItemInArray(content, 0, image);
	}
	free(text);
	free(png);
	free(rgba);
	return result;
}

static cJSON *tool_screenshot(console *c, const cJSON *args)
{
	const cJSON *file = cJSON_GetObjectItemCaseSensitive(args, "file"), *length = cJSON_GetObjectItemCaseSensitive(args, "length");
	const region *r = &REGIONS[FRAMEBUFFER];
	uint32_t size = r->size, hash = 2166136261u;
	if (length && !count_get(c, length, "length", 1, r->size, &size)) return NULL;
	if (file && !cJSON_IsString(file)) { refuse(c, "file must be a path"); return NULL; }
	/* The picture, or with length or a .bin the frame buffer's bytes. */
	int picture = !length && (!file || !suffix_is(file->valuestring, ".bin"));
	char *out = NULL;
	if (file) {
		if (!suffix_is(file->valuestring, picture ? ".png" : ".bin")) {
			refuse(c, "file must end in .png for the picture, or in .bin for the frame buffer's bytes, which length goes with: %s",
				file->valuestring);
			return NULL;
		}
		if (!(out = file_get(c, file->valuestring))) return NULL;
		if (path_type(out) != 0) { refuse(c, "%s is there already", out); free(out); return NULL; }
	}
	if (!console_look(c)) { free(out); return NULL; }
	if (picture) {
		cJSON *result = picture_answer(c, out);
		free(out);
		return result;
	}
	uint8_t *data = (uint8_t *)malloc(size);
	cJSON *o = NULL;
	if (data && memory_read(c, r->start, data, size)) {
		/* The bytes took their time on the line: what is there now is asked again by the write itself. */
		int written = out ? write_new_file(out, data, size) : 0;
		if (written != 0) {
			refuse(c, written > 0 ? "%s is there already" : "can't write %s", out);
		} else {
			/* FNV-1a, 32 bits: what the emulator's frame hashes are, of other bytes. */
			for (uint32_t i = 0; i < size; i++) hash = (hash ^ data[i]) * 16777619u;
			o = cJSON_CreateObject();
			cJSON_AddBoolToObject(o, "composed", 0);
			add_hex(o, "address", r->start);
			cJSON_AddNumberToObject(o, "length", size);
			add_hex(o, "fnv1a", hash);
			if (out) cJSON_AddStringToObject(o, "file", out);
			cJSON_AddStringToObject(o, "note", "the VDP1's frame buffer the CPU can see, the one being drawn, as bytes: not the picture on the "
				"screen, which screenshot with no length and no .bin composes");
		}
	}
	free(data);
	free(out);
	return o ? object_answer(o) : NULL;
}

typedef struct {
	const char *name;
	cJSON *(*call)(console *, const cJSON *);
	const char *description;
	/* name:type, and a ! after the ones needed */
	const char *arguments;
} tool;

static const tool TOOLS[] = {
	{ "load", tool_load, "Send a program to the console over the link and run it in place of the one there, which has to have the PC link's server open with a staging buffer. disc: an .elf, a bare .bin, or a disc's .cue with its .elf beside it, inside the project's folder: only the program goes, and it reads its files from the disc in the drive. address: hex, where a bare binary goes and starts (06004000).", "disc:string! address:string" },
	{ "status", tool_status, "Whether the program on the console answers, whether it is stopped and where, the title in the disc's header, and what the link has: its port and speed, and gdb_stub, without which nothing can stop the program or read its registers. frame is null: a console doesn't count them.", "" },
	{ "memory_map", tool_memory_map, "The memories read_memory serves on the console. Registers are not among them: a read may change them.", "" },
	{ "read_memory", tool_read_memory, "Read bytes of the console's memory while the program runs. address: hex, cached or cache-through. Or symbol: a name of the program's ELF, whose size is the length when none is given; elf: the ELF's path when load didn't send it, refused when its code isn't the console's. length: 1 to 65536 (at 52488 bits a second, 5 KB a second). What a CPU has in its cache alone can't be there: the SH-2's writes go to memory too. Status registers, the CD block, the serial port and the rest of the registers are refused, with why.", "address:string symbol:string elf:string length:integer cpu:string" },
	{ "write_memory", tool_write_memory, "Write bytes (hex) into the console's memory. The running program's own memory only with it stopped by pause.", "address:string! hex:string!" },
	{ "log", tool_log, "What the program logged and printed (log.h and stdout), oldest first, the last 2000 lines. after: only the lines past that number. While the link is open those lines come here and not out of the serial port by themselves.", "after:integer source:string" },
	{ "screenshot", tool_screenshot, "The console's frame as a PNG image, composed on the PC from VRAM, color RAM and the program's copy of the VDP2's registers, while the program stands in pc_link_poll(). file: also write it, a new .png inside the project's folder. Composes the back screen and NBG3 in cells of 16 colors; any other mode is refused by name (use the emulator's screenshot of the same disc). With length or a .bin file instead: the VDP1's frame buffer being drawn, as bytes, their hash and in file the bytes (all of it is 50 seconds at 52488 bits a second).", "file:string length:integer" },
	{ "pause", tool_pause, "Stop the program's master SH-2 where it is, with its interrupts. The slave, the sound and the VDPs go on. Needs gdb's stub started by the program.", "" },
	{ "resume", tool_resume, "Let the program go on, until pause or a breakpoint.", "" },
	{ "step", tool_step, "With the program stopped, run one instruction of the master SH-2. what: master.", "what:string!" },
	{ "registers", tool_registers, "The master SH-2's registers, with the program stopped: R0-R15, PC, PR, GBR, VBR, SR, MACH, MACL.", "cpu:string" },
	{ "write_register", tool_write_register, "Write one of the master's registers, with the program stopped. register: its name. value: hex.", "cpu:string register:string! value:string!" },
	{ "add_breakpoint", tool_add_breakpoint, "Stop the master before it runs the instruction at an address: hex, or symbol, a name of the program's ELF (elf as read_memory's). A running program is stopped for a moment to put it.", "cpu:string address:string symbol:string elf:string" },
	{ "remove_point", tool_remove_point, "Remove a breakpoint by its id. Answers the ones left.", "id:integer!" },
	{ "list_points", tool_list_points, "The breakpoints, with the stops each made.", "" }
};
#define TOOLS_COUNT (sizeof(TOOLS) / sizeof(TOOLS[0]))

static cJSON *tools_list(void)
{
	cJSON *o = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(o, "tools");
	for (size_t i = 0; i < TOOLS_COUNT; i++) {
		cJSON *t = cJSON_CreateObject(), *schema, *properties, *required;
		cJSON_AddStringToObject(t, "name", TOOLS[i].name);
		cJSON_AddStringToObject(t, "description", TOOLS[i].description);
		schema = cJSON_AddObjectToObject(t, "inputSchema");
		cJSON_AddStringToObject(schema, "type", "object");
		properties = cJSON_AddObjectToObject(schema, "properties");
		required = cJSON_AddArrayToObject(schema, "required");
		for (const char *at = TOOLS[i].arguments; *at; ) {
			char name[32], type[16];
			int length = 0;
			if (sscanf(at, "%31[^:]:%15[a-z]%n", name, type, &length) != 2) break;
			at += length;
			cJSON_AddStringToObject(cJSON_AddObjectToObject(properties, name), "type", type);
			if (*at == '!') { cJSON_AddItemToArray(required, cJSON_CreateString(name)); at++; }
			while (*at == ' ') at++;
		}
		cJSON_AddItemToArray(list, t);
	}
	return o;
}

static cJSON *tool_call(console *c, const char *name, const cJSON *args)
{
	char text[sizeof(c->error) + 64];
	c->error[0] = '\0';
	for (size_t i = 0; i < TOOLS_COUNT; i++) {
		if (strcmp(TOOLS[i].name, name) != 0) continue;
		cJSON *o = TOOLS[i].call(c, args);
		/* screenshot makes its whole answer itself, with its image. */
		if (o) return TOOLS[i].call == tool_screenshot ? o : object_answer(o);
		snprintf(text, sizeof(text), "%s: %s", name, c->error);
		return text_answer(text, 1);
	}
	for (size_t i = 0; i < sizeof(ABSENT) / sizeof(ABSENT[0]); i++) {
		if (strcmp(ABSENT[i].name, name) != 0) continue;
		snprintf(text, sizeof(text), "%s: not on a real console: %s", name, ABSENT[i].why);
		return text_answer(text, 1);
	}
	return NULL;
}

/* ---- the protocol ---- */

static void answer_put(FILE *out, const cJSON *id, cJSON *result, int code, const char *message)
{
	cJSON *o = cJSON_CreateObject();
	cJSON_AddStringToObject(o, "jsonrpc", "2.0");
	cJSON_AddItemToObject(o, "id", id ? cJSON_Duplicate(id, 1) : cJSON_CreateNull());
	if (result) {
		cJSON_AddItemToObject(o, "result", result);
	} else {
		cJSON *error = cJSON_AddObjectToObject(o, "error");
		cJSON_AddNumberToObject(error, "code", code);
		cJSON_AddStringToObject(error, "message", message);
	}
	char *text = cJSON_PrintUnformatted(o);
	if (text) {
		fprintf(out, "%s\n", text);
		fflush(out);
	}
	free(text);
	cJSON_Delete(o);
}

static cJSON *initialize(const cJSON *params)
{
	static const char *const VERSIONS[] = { "2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25" };
	const cJSON *asked = cJSON_GetObjectItemCaseSensitive(params, "protocolVersion");
	const char *version = PROTOCOL_DEFAULT;
	for (size_t i = 0; cJSON_IsString(asked) && i < sizeof(VERSIONS) / sizeof(VERSIONS[0]); i++) {
		if (strcmp(asked->valuestring, VERSIONS[i]) == 0) version = VERSIONS[i];
	}
	cJSON *o = cJSON_CreateObject(), *info;
	cJSON_AddStringToObject(o, "protocolVersion", version);
	cJSON_AddObjectToObject(cJSON_AddObjectToObject(o, "capabilities"), "tools");
	info = cJSON_AddObjectToObject(o, "serverInfo");
	cJSON_AddStringToObject(info, "name", SERVER_NAME);
	cJSON_AddStringToObject(info, "version", SERVER_VERSION);
	cJSON_AddStringToObject(o, "instructions", "A real Sega Saturn over its serial port, with the emulator's tool names. It is a machine somebody is "
		"looking at: it doesn't go back, and a write or a stop is seen on its screen. Ask it for what only it can say (timing, video, the "
		"drive, whether a program runs at all there), and the emulator for the rest.");
	return o;
}

static void request_serve(console *c, const char *line, FILE *out)
{
	cJSON *message = cJSON_Parse(line);
	if (!message) {
		answer_put(out, NULL, NULL, PARSE_ERROR, "Parse error");
		return;
	}
	const cJSON *method = cJSON_GetObjectItemCaseSensitive(message, "method"), *id = cJSON_GetObjectItemCaseSensitive(message, "id");
	const cJSON *params = cJSON_GetObjectItemCaseSensitive(message, "params");
	if (!cJSON_IsString(method)) {
		if (!cJSON_GetObjectItemCaseSensitive(message, "result") && !cJSON_GetObjectItemCaseSensitive(message, "error"))
			answer_put(out, NULL, NULL, INVALID_REQUEST, "Invalid Request");
	} else if (id) {
		if (strcmp(method->valuestring, "initialize") == 0) {
			answer_put(out, id, initialize(params), 0, NULL);
		} else if (strcmp(method->valuestring, "ping") == 0) {
			answer_put(out, id, cJSON_CreateObject(), 0, NULL);
		} else if (strcmp(method->valuestring, "tools/list") == 0) {
			answer_put(out, id, tools_list(), 0, NULL);
		} else if (strcmp(method->valuestring, "tools/call") == 0) {
			const cJSON *name = cJSON_GetObjectItemCaseSensitive(params, "name");
			cJSON *result = cJSON_IsString(name) ? tool_call(c, name->valuestring, cJSON_GetObjectItemCaseSensitive(params, "arguments")) : NULL;
			answer_put(out, id, result, INVALID_PARAMS, cJSON_IsString(name) ? "unknown tool" : "tools/call: missing name");
		} else {
			answer_put(out, id, NULL, METHOD_NOT_FOUND, "Method not found");
		}
	}
	cJSON_Delete(message);
}

/* A line of any length, without its end; NULL at the input's. */
static char *line_read(FILE *in)
{
	size_t size = 0, room = 1024;
	char *line = (char *)malloc(room);
	int ch;
	while (line && (ch = getc(in)) != EOF && ch != '\n') {
		if (size + 2 > room) {
			char *more = (char *)realloc(line, room *= 2);
			if (!more) { free(line); return NULL; }
			line = more;
		}
		line[size++] = (char)ch;
	}
	if (!line || (size == 0 && feof(in))) { free(line); return NULL; }
	if (size > 0 && line[size - 1] == '\r') size--;
	line[size] = '\0';
	return line;
}

int console_mcp(const char *port, unsigned long speed, unsigned long wait_s, const char *files)
{
	console *c = (console *)calloc(1, sizeof(*c));
	char *line;
	if (!c) return 2;
	c->port = port;
	c->files = files;
	c->line.speed = speed;
	c->line.wait_ms = (unsigned)(wait_s * 1000);
	/* The port opens at the first tool: an agent that starts with the console off is told so when it asks for it. */
	while ((line = line_read(stdin)) != NULL) {
		if (*line) request_serve(c, line, stdout);
		free(line);
	}
	/* Not left standing in a stop nobody will end. */
	if (c->open && c->debug == DEBUG_STOPPED) {
		c->points_count = 0;
		program_go(c);
	}
	if (c->open) port_close();
	for (int i = 0; i < LOG_LINES_MAX; i++) free(c->lines[i]);
	free(c->partial);
	free(c->elf);
	free(c);
	return 0;
}
