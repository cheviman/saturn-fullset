/**
 *    Name:         pc_link_core.c
 *    Description:  The PC link's protocol apart from the SCI (#1076): what each byte that comes does, what goes out, and
 *                  what a command may touch
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: 45H, the picture, #1090)
 *    Author:       Sebastian Toyos
 *
 *    The commands of antime's USB cartridge, as libssusb sends them (drivers/cart_commands.c and crc.c: the order of
 *    the bytes and the check, a CRC-8 with 07H). docs/pc-link.md is the whole of it.
 *
 *    The program's log (#1080) goes to the PC as an answer too, and never by itself: a line the PC didn't ask for would
 *    be taken by libssusb for the answer it is reading.
 *
 *    Getting back in step. Nothing marks where a command starts, and the PC sends a command and its data in one go,
 *    without waiting. So after a character is lost, or a command that isn't one, nothing that follows can be trusted
 *    to be a command: everything is thrown away until the line has been quiet for PC_LINK_QUIET_MS. A command refused
 *    for its address or its size is still in step: its data is counted and thrown away, and the answer comes at once.
 */

#include <stddef.h>
#include <string.h>

#include "pc_link-internal.h"

// The partitions of an address (SH7604 hardware manual, table 8.2, p. 216): cached and cache-through are the same
// memory; any other one isn't memory.
#define PARTITION_MASK		0xE0000000UL
#define PARTITION_THROUGH	0x20000000UL

#define HWRAM_START		0x06000000UL
#define HWRAM_END		0x06100000UL
// Under it are the vectors, the BIOS's work area, the IP.BIN and Janus's stacks (saturn.cmake's IP_MASTER_STACK_ADDR):
// the PC may read them and never write them.
#define PROGRAM_START		0x06004000UL
#define LWRAM_START		0x00200000UL
#define LWRAM_END		0x00300000UL

// What a block may be. Each takes byte accesses: work RAM; VDP1 VRAM (ST-013-R3, 2.1, "Byte access and word access are
// both possible from the CPU"); VDP2 VRAM (ST-058-R2, 1.3, byte, word and long word). A register's read or write does
// something, so none is here.
//? Sound memory by bytes: Janus's memcpy writes it so on the console (the pcm sample), but no manual's line is cited.
static const struct {
	uint32_t start;
	uint32_t end;
	uint32_t write_start;
} _memories[] = {
	{ HWRAM_START, HWRAM_END, PROGRAM_START },
	{ LWRAM_START, LWRAM_END, LWRAM_START },
	{ 0x05A00000UL, 0x05A80000UL, 0x05A00000UL },	// sound memory, 512 KB
	{ 0x05C00000UL, 0x05C80000UL, 0x05C00000UL },	// VDP1 VRAM, 512 KB
	{ 0x05E00000UL, 0x05E80000UL, 0x05E00000UL }	// VDP2 VRAM, 512 KB
};

#define MEMORIES_COUNT		(sizeof(_memories) / sizeof(_memories[0]))

// Only read, for a PC that looks at the picture (#900), and by words: color RAM takes no byte (ST-058-R2, 1.3).
//? The VDP1's frame buffer by bytes: ST-013-R3's 2.1 says it of VRAM, so words are what is safe.
static const pc_link_range_t _word_memories[] = {
	{ 0x05C80000UL, 0x05CC0000UL },	// the frame buffer being drawn, 256 KB
	{ 0x05F00000UL, 0x05F01000UL }	// color RAM, 4 KB
};

#define WORD_MEMORIES_COUNT	(sizeof(_word_memories) / sizeof(_word_memories[0]))

// CRC-8 with the polynomial 07H, high bit first, from 0: libssusb's table (drivers/crc.c), a nibble at a time.
static const uint8_t _check_table[16] = {
	0x00, 0x07, 0x0E, 0x09, 0x1C, 0x1B, 0x12, 0x15, 0x38, 0x3F, 0x36, 0x31, 0x24, 0x23, 0x2A, 0x2D
};

// Bits per second are clock / (128 x 4^n x (N + 1)) in asynchronous mode (13.2.8, p. 349).
#define RATE_DIVISOR		128UL
#define DIVISOR_N_MAX		3
#define BRR_COUNT		256UL
// How far the rate may be from the one asked for, in hundredths of a percent. The margin of a receiver of 16 clocks a
// bit is 46.875% less 9.5 times the difference of the two clocks, for a character of 10 bits (equation 1, p. 382), and
// the manual asks for 20% to 30% of it to be left: 20% is a difference of 2.82%.
#define RATE_ERROR_MAX		282UL
#define RATE_ERROR_UNIT		10000UL

bool
__pc_link_divisor_get(uint32_t clock_hz, uint32_t rate, pc_link_divisor_t *divisor)
{
	// The fastest there is needs N at 0; twice that can't round to it.
	if ((rate == 0) || (rate > (clock_hz / RATE_DIVISOR) * 2)) {
		return false;
	}

	for (uint32_t n = 0; n <= DIVISOR_N_MAX; n++) {
		const uint32_t unit = (RATE_DIVISOR << (2 * n)) * rate;
		const uint32_t count = (clock_hz + (unit / 2)) / unit;

		if (count > BRR_COUNT) {
			continue;
		}

		const uint32_t steps = (count == 0) ? 1 : count;
		const uint32_t real = clock_hz / ((RATE_DIVISOR << (2 * n)) * steps);
		const uint32_t off = (real > rate) ? (real - rate) : (rate - real);

		divisor->n = (uint8_t)n;
		divisor->brr = (uint8_t)(steps - 1);
		divisor->rate = real;

		return (((uint64_t)off * RATE_ERROR_UNIT) <= ((uint64_t)rate * RATE_ERROR_MAX));
	}

	return false;
}

uint8_t
__pc_link_check(uint8_t check, uint8_t byte)
{
	check ^= byte;
	check = (uint8_t)(check << 4) ^ _check_table[check >> 4];
	check = (uint8_t)(check << 4) ^ _check_table[check >> 4];

	return check;
}

void
__pc_link_core_init(pc_link_core_t *core)
{
	core->state = PC_LINK_STATE_IDLE;
	core->reason = PC_LINK_STATUS_OK;
	core->header_count = 0;
	core->left = 0;
	core->staged_size = 0;
	core->reply_count = 0;
	core->reply_at = 0;
	core->check_follows = false;
	core->hold = false;
	core->held = false;
	core->received = 0;
	(void)memset(&core->counts, 0, sizeof(core->counts));
}

static uint32_t
_long_get(const uint8_t *bytes)
{
	return (((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3]);
}

static uint8_t *
_long_put(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)(value >> 24);
	bytes[1] = (uint8_t)(value >> 16);
	bytes[2] = (uint8_t)(value >> 8);
	bytes[3] = (uint8_t)value;

	return (bytes + 4);
}

// Whether address and size are whole in start to end. By subtraction: a size that comes from the line can't wrap it.
static bool
_inside(uint32_t address, uint32_t size, uint32_t start, uint32_t end)
{
	return ((address >= start) && (address <= end) && (size <= (end - address)));
}

// Only for a block already inside a memory, whose end doesn't wrap.
static bool
_overlaps(uint32_t address, uint32_t size, const pc_link_range_t *range)
{
	return ((size != 0) && (address < range->end) && ((address + size) > range->start));
}

static bool
_readable(uint32_t address, uint32_t size)
{
	for (uint32_t i = 0; i < MEMORIES_COUNT; i++) {
		if (_inside(address, size, _memories[i].start, _memories[i].end)) {
			return true;
		}
	}

	return false;
}

static bool
_readable_by_words(uint32_t address, uint32_t size)
{
	for (uint32_t i = 0; i < WORD_MEMORIES_COUNT; i++) {
		if (_inside(address, size, _word_memories[i].start, _word_memories[i].end)) {
			return true;
		}
	}

	return false;
}

// With replacing, the running program isn't in the way: an EXECUTE stages what lands on it.
static bool
_writable(const pc_link_core_t *core, uint32_t address, uint32_t size, bool replacing)
{
	bool inside = false;

	for (uint32_t i = 0; i < MEMORIES_COUNT; i++) {
		inside = inside || _inside(address, size, _memories[i].write_start, _memories[i].end);
	}

	if (!inside) {
		return false;
	}

	if (!replacing) {
		for (uint32_t i = 0; i < core->areas_count; i++) {
			const uint32_t start = (uint32_t)(uintptr_t)core->areas[i].address & ~PARTITION_MASK;

			if (_inside(address, size, start, start + core->areas[i].size)) {
				return true;
			}
		}

		if (_overlaps(address, size, &core->own)) {
			return false;
		}
	}

	for (uint32_t i = 0; i < core->kept_count; i++) {
		if (_overlaps(address, size, &core->kept[i])) {
			return false;
		}
	}

	return true;
}

// Whether the PC reads one status byte after this command's data. The others answer with data or with nothing.
static bool
_has_status(uint8_t command)
{
	return ((command == PC_LINK_COMMAND_UPLOAD) || (command == PC_LINK_COMMAND_EXECUTE) || (command == PC_LINK_COMMAND_ASSET));
}

static void
_reply_start(pc_link_core_t *core, uint32_t count)
{
	core->reply_count = (uint8_t)count;
	core->reply_at = 0;
	core->left = 0;
	core->check_follows = false;
	core->state = PC_LINK_STATE_SEND;
}

static void
_status_send(pc_link_core_t *core, uint8_t status)
{
	core->reply[0] = status;
	_reply_start(core, 1);
}

// The data of a command that isn't done, still in step: thrown away with its check, and then the answer.
static void
_refuse(pc_link_core_t *core, uint8_t reason)
{
	core->counts.refused++;
	core->reason = reason;
	core->left = core->size;
	core->state = PC_LINK_STATE_DISCARD;
}

static void
_noise(pc_link_core_t *core, uint8_t reason)
{
	core->reason = reason;
	core->state = PC_LINK_STATE_NOISE;
}

// The place of the bytes from core->next on, and how many go there one after another.
static void
_piece_next(pc_link_core_t *core)
{
	const uint32_t address = core->next;

	uint32_t piece = core->left;

	if ((core->command == PC_LINK_COMMAND_EXECUTE) && (address < core->own.end) &&
	    ((core->own.start <= address) || ((core->own.start - address) < piece))) {
		if (address < core->own.start) {
			piece = core->own.start - address;
			core->place = PC_LINK_AT(address);
		} else {
			piece = ((core->own.end - address) < piece) ? (core->own.end - address) : piece;
			core->place = PC_LINK_AT(core->staged_from + (address - core->staged_address));
		}
	} else {
		core->place = PC_LINK_AT(address);
	}

	core->piece = piece;
	core->next = address + piece;
}

static void
_body_start(pc_link_core_t *core)
{
	core->left = core->size;
	core->piece = 0;
	core->state = (core->size == 0) ? PC_LINK_STATE_CHECK : PC_LINK_STATE_BODY;
}

static void
_download_start(pc_link_core_t *core)
{
	core->words = _readable_by_words(core->address, core->size);

	if (!core->words && !_readable(core->address, core->size)) {
		// The PC expects the bytes themselves, so there is nothing to say no with: it gives up by itself, and a
		// made-up answer could pass for the memory's.
		core->counts.refused++;
		core->state = PC_LINK_STATE_IDLE;
		return;
	}

	core->check = 0;
	core->place = PC_LINK_AT(core->address);
	_reply_start(core, 0);
	core->left = core->size;
	core->check_follows = true;
}

// A status, the position of the first byte, how many, the bytes, and the check of all but the status.
static void
_log_start(pc_link_core_t *core)
{
	uint32_t first = 0;

	const uint32_t count = (core->text == NULL) ? 0 : core->text->start(core->entry, core->size, &first);
	const uint8_t * const end = _long_put(_long_put(&core->reply[1], first), count);

	core->reply[0] = PC_LINK_STATUS_OK;
	core->check = 0;

	for (const uint8_t *byte = &core->reply[1]; byte < end; byte++) {
		core->check = __pc_link_check(core->check, *byte);
	}

	_reply_start(core, (uint32_t)(end - core->reply));
	core->next = first;
	core->left = count;
	core->check_follows = true;
}

static void
_execute_start(pc_link_core_t *core)
{
	core->staged_size = 0;

	//? What antime's four bytes after the size mean isn't written in anything read; libssusb sends zeros.
	if (_long_get(&core->header[9]) != 0) {
		_refuse(core, PC_LINK_STATUS_ARGUMENT);
		return;
	}

	const pc_link_range_t * const own = &core->own;
	const bool work_ram = _inside(core->address, core->size, PROGRAM_START, HWRAM_END) ||
	    _inside(core->address, core->size, LWRAM_START, LWRAM_END);
	// With no data the program is already there, put there by uploads, which never land on this one.
	const bool nothing = (core->size == 0) &&
	    ((core->address >= HWRAM_END) || ((core->address >= own->start) && (core->address < own->end)));

	if (((core->address & 1) != 0) || !work_ram || nothing || !_writable(core, core->address, core->size, true)) {
		_refuse(core, PC_LINK_STATUS_ADDRESS);
		return;
	}

	if (_overlaps(core->address, core->size, own)) {
		const uint32_t end = core->address + core->size;
		const uint32_t from = (core->address > own->start) ? core->address : own->start;
		const uint32_t to = (end < own->end) ? end : own->end;

		if ((to - from) > core->staging_size) {
			_refuse(core, PC_LINK_STATUS_ROOM);
			return;
		}

		core->staged_address = from;
		core->staged_from = core->staging;
		core->staged_size = to - from;
	}

	_body_start(core);
}

static void
_asset_start(pc_link_core_t *core)
{
	const uint32_t index = _long_get(&core->header[1]);

	if (index >= core->assets_count) {
		_refuse(core, PC_LINK_STATUS_ASSET);
		return;
	}

	const pc_link_asset_t * const asset = core->assets[index];

	core->address = index;

	if (_long_get(&core->header[9]) != asset->layout) {
		_refuse(core, PC_LINK_STATUS_LAYOUT);
		return;
	}

	if (core->size != asset->size) {
		_refuse(core, PC_LINK_STATUS_SIZE);
		return;
	}

	if (core->size > core->staging_size) {
		_refuse(core, PC_LINK_STATUS_ROOM);
		return;
	}

	_body_start(core);

	core->place = PC_LINK_AT(core->staging);
	core->piece = core->size;

	// Unlike the cartridge's, the check covers the command too.
	for (uint32_t i = 0; i < PC_LINK_HEADER_LONG; i++) {
		core->check = __pc_link_check(core->check, core->header[i]);
	}
}

// A status, how many bytes, those from reply[2] to end, and their check.
static void
_info_send(pc_link_core_t *core, const uint8_t *end)
{
	const uint32_t count = (uint32_t)(end - &core->reply[2]);

	core->reply[0] = PC_LINK_STATUS_OK;
	core->reply[1] = (uint8_t)count;

	uint8_t check = 0;

	for (uint32_t i = 0; i < count; i++) {
		check = __pc_link_check(check, core->reply[2 + i]);
	}

	core->reply[2 + count] = check;

	core->counts.done++;
	_reply_start(core, count + 3);
}

static void
_asset_info_start(pc_link_core_t *core)
{
	const uint32_t index = _long_get(&core->header[1]);

	if (index >= core->assets_count) {
		core->counts.refused++;
		_status_send(core, PC_LINK_STATUS_ASSET);
		return;
	}

	const pc_link_asset_t * const asset = core->assets[index];

	uint8_t *end = _long_put(&core->reply[2], asset->layout);

	end = _long_put(end, asset->size);

	const size_t length = strlen(asset->name);
	const size_t room = (length > PC_LINK_NAME_MAX) ? PC_LINK_NAME_MAX : length;

	*end++ = (uint8_t)room;
	(void)memcpy(end, asset->name, room);

	_info_send(core, end + room);
}

static void
_command_start(pc_link_core_t *core)
{
	core->entry = _long_get(&core->header[1]);
	core->address = core->entry & ~PARTITION_MASK;
	core->size = _long_get(&core->header[5]);
	core->next = core->address;
	core->check = 0;

	const uint32_t partition = core->entry & PARTITION_MASK;
	const bool memory = (partition == 0) || (partition == PARTITION_THROUGH);

	switch (core->command) {
	case PC_LINK_COMMAND_DOWNLOAD:
		if (!memory) {
			// No memory is there, so _readable says no.
			core->address = 0;
			core->size = 1;
		}
		_download_start(core);
		break;
	case PC_LINK_COMMAND_UPLOAD:
		if (!memory || !_writable(core, core->address, core->size, false)) {
			_refuse(core, PC_LINK_STATUS_ADDRESS);
		} else {
			_body_start(core);
		}
		break;
	case PC_LINK_COMMAND_EXECUTE:
		if (!memory) {
			_refuse(core, PC_LINK_STATUS_ADDRESS);
		} else {
			_execute_start(core);
		}
		break;
	case PC_LINK_COMMAND_INFO: {
		uint8_t * const end = _long_put(_long_put(&core->reply[2],
		    ((uint32_t)PC_LINK_VERSION << 24) | core->assets_count), core->staging_size);

		_info_send(core, end);
		break;
	}
	case PC_LINK_COMMAND_ASSET_INFO:
		_asset_info_start(core);
		break;
	case PC_LINK_COMMAND_LOG:
		_log_start(core);
		break;
	case PC_LINK_COMMAND_DEBUG: {
		const uint16_t debug = (core->guest != NULL) ? core->guest->debug(core->entry) : (PC_LINK_DEBUG_NONE << 8);

		core->reply[2] = (uint8_t)(debug >> 8);
		core->reply[3] = (uint8_t)debug;

		_info_send(core, &core->reply[4]);
		break;
	}
	case PC_LINK_COMMAND_PICTURE: {
		// 1 holds the program, 0 lets it go; held says whether it stands in its loop already.
		core->hold = (core->entry != 0);
		core->reply[2] = (uint8_t)core->held;

		_info_send(core, _long_put(&core->reply[3], core->registers));
		break;
	}
	default:
		_asset_start(core);
		break;
	}
}

// The bytes a command has before its data; 0 for one there isn't.
static uint32_t
_header_size(uint8_t command)
{
	switch (command) {
	case PC_LINK_COMMAND_DOWNLOAD:
	case PC_LINK_COMMAND_UPLOAD:
	case PC_LINK_COMMAND_INFO:
	case PC_LINK_COMMAND_ASSET_INFO:
	case PC_LINK_COMMAND_LOG:
	case PC_LINK_COMMAND_DEBUG:
	case PC_LINK_COMMAND_PICTURE:
		return PC_LINK_HEADER_SHORT;
	case PC_LINK_COMMAND_EXECUTE:
	case PC_LINK_COMMAND_ASSET:
		return PC_LINK_HEADER_LONG;
	default:
		return 0;
	}
}

bool
__pc_link_core_command(uint8_t byte)
{
	return (_header_size(byte) != 0);
}

void
__pc_link_core_receive(pc_link_core_t *core, uint8_t byte)
{
	core->received++;

	switch (core->state) {
	case PC_LINK_STATE_IDLE:
		if (_header_size(byte) == 0) {
			if ((core->guest != NULL) && core->guest->byte(byte)) {
				break;
			}
			core->counts.refused++;
			_noise(core, PC_LINK_STATUS_OK);
			break;
		}
		core->command = byte;
		core->header[0] = byte;
		core->header_count = 1;
		core->state = PC_LINK_STATE_HEADER;
		break;
	case PC_LINK_STATE_HEADER:
		core->header[core->header_count++] = byte;
		if (core->header_count == _header_size(core->command)) {
			_command_start(core);
		}
		break;
	case PC_LINK_STATE_BODY:
		if (core->piece == 0) {
			_piece_next(core);
		}
		*core->place++ = byte;
		core->piece--;
		core->check = __pc_link_check(core->check, byte);
		if (--core->left == 0) {
			core->state = PC_LINK_STATE_CHECK;
		}
		break;
	case PC_LINK_STATE_CHECK:
		if (byte == core->check) {
			core->state = PC_LINK_STATE_DONE;
		} else {
			core->counts.damaged++;
			_status_send(core, PC_LINK_STATUS_CHECK);
		}
		break;
	case PC_LINK_STATE_DISCARD:
		// left is the data's, and this byte the check that follows it.
		if (core->left == 0) {
			_status_send(core, core->reason);
		} else {
			core->left--;
		}
		break;
	case PC_LINK_STATE_SEND:
		// The PC sends a command and reads all of its answer: one that sends now isn't reading this one, and where
		// what it sends starts isn't known.
		_noise(core, PC_LINK_STATUS_OK);
		break;
	case PC_LINK_STATE_NOISE:
	case PC_LINK_STATE_DONE:
	case PC_LINK_STATE_RUN:
		break;
	}
}

void
__pc_link_core_lost(pc_link_core_t *core)
{
	core->received++;

	switch (core->state) {
	case PC_LINK_STATE_BODY:
	case PC_LINK_STATE_CHECK:
		core->counts.damaged++;
		_noise(core, PC_LINK_STATUS_LINE);
		break;
	case PC_LINK_STATE_HEADER:
		core->counts.damaged++;
		_noise(core, _has_status(core->command) ? PC_LINK_STATUS_LINE : PC_LINK_STATUS_OK);
		break;
	case PC_LINK_STATE_IDLE:
		_noise(core, PC_LINK_STATUS_OK);
		break;
	case PC_LINK_STATE_DISCARD:
		// Its count is lost, and its reason stays.
		_noise(core, core->reason);
		break;
	case PC_LINK_STATE_SEND:
		_noise(core, PC_LINK_STATUS_OK);
		break;
	case PC_LINK_STATE_NOISE:
	case PC_LINK_STATE_DONE:
	case PC_LINK_STATE_RUN:
		break;
	}
}

void
__pc_link_core_cancel(pc_link_core_t *core, uint8_t status)
{
	switch (core->state) {
	case PC_LINK_STATE_BODY:
	case PC_LINK_STATE_CHECK:
		core->counts.refused++;
		core->reason = status;
		core->state = PC_LINK_STATE_DISCARD;
		break;
	case PC_LINK_STATE_DONE:
		core->counts.refused++;
		_status_send(core, status);
		break;
	default:
		// Not checked against anything yet, or refused already.
		break;
	}
}

void
__pc_link_core_quiet(pc_link_core_t *core)
{
	uint8_t reason = PC_LINK_STATUS_OK;

	switch (core->state) {
	case PC_LINK_STATE_HEADER:
		// The PC sends a command's bytes together: nobody waits for an answer to half of one.
		core->counts.damaged++;
		break;
	case PC_LINK_STATE_BODY:
	case PC_LINK_STATE_CHECK:
		core->counts.damaged++;
		reason = PC_LINK_STATUS_LINE;
		break;
	case PC_LINK_STATE_DISCARD:
	case PC_LINK_STATE_NOISE:
		reason = core->reason;
		break;
	default:
		return;
	}

	if (reason == PC_LINK_STATUS_OK) {
		core->state = PC_LINK_STATE_IDLE;
	} else {
		_status_send(core, reason);
	}
}

bool
__pc_link_core_send(pc_link_core_t *core, uint8_t *byte)
{
	if (core->state != PC_LINK_STATE_SEND) {
		return false;
	}

	if (core->reply_at < core->reply_count) {
		*byte = core->reply[core->reply_at++];
	} else if (core->left != 0) {
		if (core->command == PC_LINK_COMMAND_LOG) {
			*byte = core->text->byte(core->next++);
		} else {
			*byte = core->words ? PC_LINK_WORD_BYTE(core->place) : *core->place;
			core->place++;
		}
		core->check = __pc_link_check(core->check, *byte);
		core->left--;
	} else {
		*byte = core->check;
		core->check_follows = false;
		core->counts.done++;
	}

	if ((core->reply_at == core->reply_count) && !core->check_follows) {
		const bool run = (core->command == PC_LINK_COMMAND_EXECUTE) && (core->reply[0] == PC_LINK_STATUS_OK);

		core->state = run ? PC_LINK_STATE_RUN : PC_LINK_STATE_IDLE;
	}

	return true;
}

void
__pc_link_core_answer(pc_link_core_t *core, uint8_t status)
{
	if (core->state != PC_LINK_STATE_DONE) {
		return;
	}

	core->counts.done++;
	_status_send(core, status);
}

// Written at the addresses the program gave, through the cache: a write goes to the cache and to memory (SH7604 hardware
// manual, 8.4.3, p. 219), so this CPU reads the new data at any address. The staging buffer is read past the cache, where
// the receive wrote it.
void
__pc_link_core_asset_put(const pc_link_core_t *core)
{
	const pc_link_asset_t * const asset = core->assets[core->address];

	const uint8_t *from = PC_LINK_AT(core->staging);
	uint32_t left = asset->size;

	for (uint32_t i = 0; (i < asset->parts_count) && (left != 0); i++) {
		const uint32_t size = (asset->parts[i].size < left) ? asset->parts[i].size : left;
		const uint32_t whole = (size + 3) & ~3UL;

		(void)memcpy(asset->parts[i].address, from, size);

		from += whole;
		left -= (whole < left) ? whole : left;
	}
}
