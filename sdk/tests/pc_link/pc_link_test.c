/**
 *    Name:         pc_link_test.c
 *    Description:  pc_link_test (#1076, #28): the PC link's protocol (pc_link_core.c) against a client that sends what
 *                  libssusb sends, over a line that changes, loses or cuts what goes by. Each case says its name when
 *                  it fails, which is how CMakeLists.txt's controls know they broke what they meant to
 *    Version:      0.3.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.3.0: 45H, #1090), 27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The client's bytes are written here again from docs/pc-link.md, and not taken from the core: the order of a
 *    command's bytes, and the check by the long division of its polynomial, a bit at a time.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pc_link-internal.h"

#define HWRAM_BASE	0x06000000UL
#define LWRAM_BASE	0x00200000UL
#define SOUND_BASE	0x05A00000UL
#define VDP1_BASE	0x05C00000UL
#define VDP2_BASE	0x05E00000UL
#define FRAME_BASE	0x05C80000UL
#define FRAME_SIZE	0x00040000UL
#define COLOR_BASE	0x05F00000UL
#define COLOR_SIZE	0x00001000UL
#define MB		0x00100000UL
#define HALF_MB		0x00080000UL

#define PROGRAM_BASE	0x06004000UL
#define AREA_BASE	0x06080000UL
#define AREA_SIZE	0x00010000UL
#define STAGING_BASE	0x00240000UL
#define STAGING_SIZE	0x00020000UL	// without the run's part
#define KEPT_BASE	0x002F0000UL

#define THROUGH		0x20000000UL
#define NOTHING		(-1)

typedef struct memory {
	uint32_t base;
	uint32_t size;
	uint8_t bytes[MB];
} memory_t;

static memory_t _memories[] = {
	{ HWRAM_BASE, MB, { 0 } },
	{ LWRAM_BASE, MB, { 0 } },
	{ SOUND_BASE, HALF_MB, { 0 } },
	{ VDP1_BASE, HALF_MB, { 0 } },
	{ VDP2_BASE, HALF_MB, { 0 } },
	{ FRAME_BASE, FRAME_SIZE, { 0 } },
	{ COLOR_BASE, COLOR_SIZE, { 0 } }
};

#define MEMORIES_COUNT	(sizeof(_memories) / sizeof(_memories[0]))

static uint8_t _logo_cells[37];
static uint8_t _logo_palette[32];
static const pc_link_area_t _logo_parts[] = {
	{ _logo_cells, sizeof(_logo_cells) },
	{ _logo_palette, sizeof(_logo_palette) }
};
// The first part's 37 bytes end on 40.
#define LOGO_SIZE	72
#define LOGO_LAYOUT	0x1234ABCDUL
static const pc_link_asset_t _logo = { "logo", LOGO_LAYOUT, LOGO_SIZE, _logo_parts, 2 };
static uint8_t _big_bytes[4];
static const pc_link_area_t _big_part = { _big_bytes, sizeof(_big_bytes) };
static const pc_link_asset_t _big = { "big", 1, STAGING_SIZE + 4, &_big_part, 1 };
static const pc_link_asset_t * const _assets[] = { &_logo, &_big };

static const pc_link_area_t _areas[] = { { (void *)(uintptr_t)AREA_BASE, AREA_SIZE } };

// The program's log: LOG_LENGTH bytes in all, of which the PC has those before _log_tail.
#define LOG_LENGTH	500U
static uint32_t _log_tail;

static uint8_t
_log_byte(uint32_t position)
{
	return (uint8_t)((position * 7) + (position >> 8));
}

static uint32_t
_log_start(uint32_t position, uint32_t room, uint32_t *first)
{
	if ((position >= _log_tail) && (position <= LOG_LENGTH)) {
		_log_tail = position;
	}
	*first = _log_tail;

	return ((LOG_LENGTH - _log_tail) < room) ? (LOG_LENGTH - _log_tail) : room;
}

static const pc_link_text_t _text = { _log_start, _log_byte };

static pc_link_core_t _core;
static uint32_t _ran;		// the entry of the program that was run, 0 for none
static int _failed;
static const char *_case;

static void
_check(bool good, const char *what)
{
	if (!good) {
		printf("FAIL %s: %s\n", _case, what);
		_failed++;
	}
}

uint8_t *
pc_link_host_at(uint32_t address)
{
	for (uint32_t i = 0; i < MEMORIES_COUNT; i++) {
		if ((address >= _memories[i].base) && ((address - _memories[i].base) < _memories[i].size)) {
			return &_memories[i].bytes[address - _memories[i].base];
		}
	}

	// The core asked for an address it had to refuse.
	printf("FAIL %s: address %08lX\n", _case, (unsigned long)address);
	exit(1);
}

static uint32_t _word_bytes;

uint8_t
pc_link_host_word_byte(const uint8_t *place)
{
	_word_bytes++;

	return *place;
}

static uint8_t
_crc(uint8_t crc, const uint8_t *bytes, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		crc ^= bytes[i];
		for (int bit = 0; bit < 8; bit++) {
			crc = (uint8_t)((crc & 0x80) ? ((crc << 1) ^ 0x07) : (crc << 1));
		}
	}

	return crc;
}

static void
_start(const char *name)
{
	_case = name;
	_ran = 0;

	for (uint32_t i = 0; i < MEMORIES_COUNT; i++) {
		(void)memset(_memories[i].bytes, 0xEE, MB);
	}
	(void)memset(_logo_cells, 0, sizeof(_logo_cells));
	(void)memset(_logo_palette, 0, sizeof(_logo_palette));

	(void)memset(&_core, 0, sizeof(_core));
	_core.own.start = PROGRAM_BASE;
	_core.own.end = HWRAM_BASE + MB;
	_core.kept[0].start = KEPT_BASE;
	_core.kept[0].end = LWRAM_BASE + MB;
	_core.kept[1].start = STAGING_BASE;
	_core.kept[1].end = STAGING_BASE + STAGING_SIZE + PC_LINK_STAGING_RUN_SIZE;
	_core.kept_count = 2;
	_core.staging = STAGING_BASE;
	_core.staging_size = STAGING_SIZE;
	_core.areas = _areas;
	_core.areas_count = 1;
	_core.assets = _assets;
	_core.assets_count = 2;
	_core.text = &_text;
	_log_tail = 0;
	__pc_link_core_init(&_core);
}

// pc_link_poll()'s part.
static void
_poll(void)
{
	if (_core.state == PC_LINK_STATE_DONE) {
		if (_core.command == PC_LINK_COMMAND_ASSET) {
			__pc_link_core_asset_put(&_core);
		}
		__pc_link_core_answer(&_core, PC_LINK_STATUS_OK);
	} else if (_core.state == PC_LINK_STATE_RUN) {
		if (_core.staged_size != 0) {
			(void)memmove(pc_link_host_at(_core.staged_address), pc_link_host_at(_core.staged_from), _core.staged_size);
		}
		_ran = _core.entry;
		_core.state = PC_LINK_STATE_IDLE;
	}
}

static void
_send(const uint8_t *bytes, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		__pc_link_core_receive(&_core, bytes[i]);
	}
}

// What the console answers until it stops.
static uint32_t
_answer(uint8_t *bytes, uint32_t room)
{
	uint32_t count = 0;
	uint8_t byte;

	for (int turn = 0; turn < 2; turn++) {
		_poll();
		while (__pc_link_core_send(&_core, &byte)) {
			if (count < room) {
				bytes[count] = byte;
			}
			count++;
			if (count > MB) {
				printf("FAIL %s: an answer with no end\n", _case);
				exit(1);
			}
		}
	}
	_poll();

	return count;
}

// The one status byte; NOTHING when it said nothing, -2 when it said more.
static int
_status(void)
{
	uint8_t bytes[2];
	const uint32_t count = _answer(bytes, sizeof(bytes));

	return (count == 0) ? NOTHING : ((count == 1) ? bytes[0] : -2);
}

static uint32_t
_header(uint8_t *bytes, uint8_t command, uint32_t address, uint32_t size)
{
	const uint32_t values[2] = { address, size };

	bytes[0] = command;
	for (int i = 0; i < 8; i++) {
		bytes[1 + i] = (uint8_t)(values[i / 4] >> (24 - (8 * (i % 4))));
	}

	return 9;
}

#define MESSAGE_ROOM	(0x00030000UL)

static uint8_t _message[MESSAGE_ROOM];
static uint8_t _data[MESSAGE_ROOM];

static void
_data_make(uint32_t seed)
{
	for (uint32_t i = 0; i < sizeof(_data); i++) {
		seed = (seed * 1664525U) + 1013904223U;
		_data[i] = (uint8_t)(seed >> 24);
	}
}

// A whole command with its data and its check, in _message; its length.
static uint32_t
_message_make(uint8_t command, uint32_t address, uint32_t size, uint32_t word)
{
	uint32_t count = _header(_message, command, address, size);

	if ((command == PC_LINK_COMMAND_EXECUTE) || (command == PC_LINK_COMMAND_ASSET)) {
		uint8_t bytes[9];

		(void)_header(bytes, 0, word, 0);
		(void)memcpy(&_message[count], &bytes[1], 4);
		count += 4;
	}
	(void)memcpy(&_message[count], _data, size);

	const uint8_t start = (command == PC_LINK_COMMAND_ASSET) ? _crc(0, _message, count) : 0;

	_message[count + size] = _crc(start, _data, size);

	return (count + size + 1);
}

static int
_upload(uint32_t address, uint32_t size)
{
	_send(_message, _message_make(PC_LINK_COMMAND_UPLOAD, address, size, 0));

	return _status();
}

static int
_execute(uint32_t address, uint32_t size)
{
	_send(_message, _message_make(PC_LINK_COMMAND_EXECUTE, address, size, 0));

	return _status();
}

static uint32_t
_download(uint32_t address, uint32_t size, uint8_t *bytes, uint32_t room)
{
	uint8_t header[9];

	_send(header, _header(header, PC_LINK_COMMAND_DOWNLOAD, address, size));

	return _answer(bytes, room);
}

static bool
_same(uint32_t address, const uint8_t *bytes, uint32_t size)
{
	return (memcmp(pc_link_host_at(address), bytes, size) == 0);
}

static bool
_untouched(uint32_t address, uint32_t size)
{
	const uint8_t * const bytes = pc_link_host_at(address);

	for (uint32_t i = 0; i < size; i++) {
		if (bytes[i] != 0xEE) {
			return false;
		}
	}

	return true;
}

// The line is in step again: a command after what went wrong is done as any other.
static void
_works(void)
{
	static uint8_t back[1001];

	_check(_core.state == PC_LINK_STATE_IDLE, "not waiting for a command");
	_check(_upload(VDP2_BASE + 0x100, 1000) == PC_LINK_STATUS_OK, "the next upload");
	_check((_download(VDP2_BASE + 0x100, 1000, back, sizeof(back)) == 1001) && (memcmp(back, _data, 1000) == 0),
	    "the next download");
}

static void
_case_transfers(void)
{
	static uint8_t back[0x10001];
	static const uint32_t places[] = {
		AREA_BASE, LWRAM_BASE, SOUND_BASE + 0x1001, VDP1_BASE, VDP2_BASE + HALF_MB - 0x4000, AREA_BASE + THROUGH
	};

	_start("transfers");

	for (uint32_t i = 0; i < (sizeof(places) / sizeof(places[0])); i++) {
		_data_make(i);
		_check(_upload(places[i], 0x4000) == PC_LINK_STATUS_OK, "an upload's status");
		_check(_same(places[i] & ~THROUGH, _data, 0x4000), "an upload's bytes");
		_check(_download(places[i], 0x4000, back, sizeof(back)) == 0x4001, "a download's length");
		_check(memcmp(back, _data, 0x4000) == 0, "a download's bytes");
		_check(back[0x4000] == _crc(0, _data, 0x4000), "a download's check");
	}

	_check(_upload(AREA_BASE, AREA_SIZE) == PC_LINK_STATUS_OK, "an area whole");
	_check(_upload(AREA_BASE, 0) == PC_LINK_STATUS_OK, "an upload of nothing");
	_check(_download(HWRAM_BASE, 16, back, sizeof(back)) == 17, "the BIOS's work area read");
	_check(_core.counts.done == 15, "the count of commands done");
	_check((_core.counts.refused == 0) && (_core.counts.damaged == 0), "a command counted as lost");
}

static void
_case_execute(void)
{
	_start("execute");
	_data_make(1);
	// The part under low work RAM's staging, and all of high work RAM's staged.
	_check(_execute(PROGRAM_BASE, STAGING_SIZE) == PC_LINK_STATUS_OK, "a program as large as the staging");
	_check(_ran == PROGRAM_BASE, "it runs");
	_check(_same(PROGRAM_BASE, _data, STAGING_SIZE), "its bytes");
	_works();

	_start("execute");
	_check(_execute(LWRAM_BASE + 2 + THROUGH, 0x1001) == PC_LINK_STATUS_OK, "a program in low work RAM");
	_check(_ran == (LWRAM_BASE + 2 + THROUGH), "it runs where the PC said");
	_check(_same(LWRAM_BASE + 2, _data, 0x1001), "its bytes");
	_check(_core.staged_size == 0, "nothing staged");

	// What it stages isn't written over the running program before the check is right.
	_start("execute damaged");
	const uint32_t count = _message_make(PC_LINK_COMMAND_EXECUTE, PROGRAM_BASE, 0x1000, 0);

	_message[500] ^= 0x10;
	_send(_message, count);
	_check(_status() == PC_LINK_STATUS_CHECK, "the check");
	_check(_ran == 0, "it ran");
	_check(_untouched(PROGRAM_BASE, 0x1000), "the running program's bytes");
	_works();

	_start("execute refused");
	_check(_execute(PROGRAM_BASE, STAGING_SIZE + 1) == PC_LINK_STATUS_ROOM, "more than the staging");
	_check(_execute(PROGRAM_BASE + 1, 0x100) == PC_LINK_STATUS_ADDRESS, "an odd entry");
	_check(_execute(VDP2_BASE, 0x100) == PC_LINK_STATUS_ADDRESS, "a program in VRAM");
	_check(_execute(STAGING_BASE - 0x100, 0x200) == PC_LINK_STATUS_ADDRESS, "one over the staging");
	_check(_execute(PROGRAM_BASE, 0) == PC_LINK_STATUS_ADDRESS, "the running program itself");
	_send(_message, _message_make(PC_LINK_COMMAND_EXECUTE, PROGRAM_BASE, 16, 1));
	_check(_status() == PC_LINK_STATUS_ARGUMENT, "the word nobody knows");
	_check(_ran == 0, "one ran");
	_check(_untouched(PROGRAM_BASE, 0x100), "the running program's bytes");
	_works();
}

// The bytes of a block that is partly on the running program: under it at once, on it when the check is right.
static void
_case_straddle(void)
{
	_start("straddle");
	_core.own.start = AREA_BASE;
	_core.own.end = AREA_BASE + 0x1000;
	_data_make(9);
	_check(_execute(AREA_BASE - 0x101 - 1, 0x2000) == PC_LINK_STATUS_OK, "the status");
	_check(_core.staged_size == 0x1000, "what is staged");
	_check(_same(AREA_BASE - 0x102, _data, 0x2000), "its bytes");
}

// The memories a byte access isn't safe in: each byte out of its word, and nothing else by words.
static void
_case_words(void)
{
	static const uint32_t places[] = { COLOR_BASE + 1, FRAME_BASE + FRAME_SIZE - 301 };
	static uint8_t back[302];

	_start("words");
	_data_make(3);
	for (uint32_t i = 0; i < 2; i++) {
		(void)memcpy(pc_link_host_at(places[i]), _data, 301);
		_word_bytes = 0;
		_check((_download(places[i], 301, back, sizeof(back)) == 302) && (memcmp(back, _data, 301) == 0), "the bytes");
		_check(_word_bytes == 301, "a byte not read by its word");
	}

	_word_bytes = 0;
	_check((_download(VDP1_BASE, 16, back, sizeof(back)) == 17) && (_word_bytes == 0), "VRAM by words");
	_works();
}

static void
_case_damaged(void)
{
	// Every byte of a short upload changed on the way, a bit at a time.
	_data_make(2);
	for (uint32_t at = 9; at < (9 + 32 + 1); at++) {
		_start("changed byte");
		const uint32_t count = _message_make(PC_LINK_COMMAND_UPLOAD, AREA_BASE, 32, 0);

		_message[at] ^= (uint8_t)(1 << (at % 8));
		_send(_message, count);
		_check(_status() == PC_LINK_STATUS_CHECK, "the status");
		_check(_core.counts.damaged == 1, "the count");
	}
	_works();
}

static void
_case_lost(void)
{
	// The SCI saw the loss, and said so: whatever follows isn't taken for commands, and the answer comes when the
	// line is quiet.
	_data_make(3);
	for (uint32_t at = 1; at < 40; at++) {
		_start("lost byte");
		uint32_t count = _message_make(PC_LINK_COMMAND_UPLOAD, AREA_BASE, 32, 0);

		_send(_message, at);
		__pc_link_core_lost(&_core);
		_send(&_message[at + 1], count - at - 1);
		// As many as the PC said, one of them noise.
		_send(_message, 1);
		_check(_status() == NOTHING, "an answer before the line was quiet");
		__pc_link_core_quiet(&_core);
		_check(_status() == PC_LINK_STATUS_LINE, "the status");
		_works();

		// Nobody saw it: the PC sent one less than it said.
		_start("lost byte unseen");
		count = _message_make(PC_LINK_COMMAND_UPLOAD, AREA_BASE, 32, 0);
		_send(_message, at);
		_send(&_message[at + 1], count - at - 1);
		const int early = _status();

		__pc_link_core_quiet(&_core);
		const int late = _status();

		_check((early != PC_LINK_STATUS_OK) && (late != PC_LINK_STATUS_OK), "it passed");
		_check(_untouched(PROGRAM_BASE, 0x1000), "the program's bytes");
		_check(_core.state == PC_LINK_STATE_IDLE, "not waiting for a command");
	}
}

static void
_case_cut(void)
{
	_data_make(4);
	for (uint32_t at = 1; at < 42; at++) {
		_start("cut");
		(void)_message_make(PC_LINK_COMMAND_UPLOAD, AREA_BASE, 32, 0);
		_send(_message, at);
		_check(_status() == NOTHING, "an answer to half a command");
		__pc_link_core_quiet(&_core);
		// Half a header says nothing: nobody has sent a command yet.
		_check(_status() == ((at < 9) ? NOTHING : PC_LINK_STATUS_LINE), "the status");
		_works();
	}

	// The PC starts again without waiting: what comes in the middle of an answer isn't a command.
	_start("cut answer");
	uint8_t header[9];
	uint8_t byte;

	_send(header, _header(header, PC_LINK_COMMAND_DOWNLOAD, AREA_BASE, 100));
	for (int i = 0; i < 10; i++) {
		(void)__pc_link_core_send(&_core, &byte);
	}
	_send(header, sizeof(header));
	_check(_status() == NOTHING, "it goes on");
	__pc_link_core_quiet(&_core);
	_works();
}

static void
_case_unknown(void)
{
	// Everything but what it knows.
	for (int command = 0; command < 256; command++) {
		if ((command == 1) || (command == 2) || (command == 6) || ((command >= 0x40) && (command <= 0x45))) {
			continue;
		}
		_start("unknown command");
		(void)_message_make(PC_LINK_COMMAND_UPLOAD, AREA_BASE, 32, 0);
		_message[0] = (uint8_t)command;
		_send(_message, 42);
		_check(_status() == NOTHING, "an answer");
		_check(_untouched(AREA_BASE, 32), "memory");
		__pc_link_core_quiet(&_core);
		_check(_status() == NOTHING, "an answer once quiet");
		_check(_core.counts.refused == 1, "the count");
	}
	_works();
}

// gdb's stub on the line (#91): what starts none of the server's commands is the guest's, or noise.
static uint8_t _guest_bytes[8];
static uint32_t _guest_count;
static uint32_t _guest_value;

static bool
_guest_byte(uint8_t byte)
{
	if ((byte != '$') && (byte != 0x03)) {
		return false;
	}
	_guest_bytes[_guest_count++ % sizeof(_guest_bytes)] = byte;

	return true;
}

static uint16_t
_guest_debug(uint32_t value)
{
	_guest_value = value;

	return (PC_LINK_DEBUG_STOPPED << 8) | 5;
}

// 45H (#1090): it holds the program for its loop to see, and says whether that stands already and where the VDP2
// registers' copy is.
static void
_case_picture(void)
{
	static const uint8_t going[] = { 0, 5, 0, 0x06, 0x01, 0x23, 0x40 };
	uint8_t bytes[16];
	uint8_t header[9];

	_start("picture");
	_core.registers = 0x06012340;
	_send(header, _header(header, PC_LINK_COMMAND_PICTURE, 1, 0));
	_check((_answer(bytes, sizeof(bytes)) == 8) && (memcmp(bytes, going, 7) == 0) && (bytes[7] == _crc(0, &bytes[2], 5)),
	    "what it says");
	_check(_core.hold, "it holds");

	_core.held = true;
	_send(header, _header(header, PC_LINK_COMMAND_PICTURE, 0, 0));
	_check((_answer(bytes, sizeof(bytes)) == 8) && (bytes[2] == 1), "it stood");
	_check(!_core.hold, "and goes");
	_works();
}

static void
_case_debug(void)
{
	static const pc_link_guest_t guest = { .byte = _guest_byte, .debug = _guest_debug };
	static const uint8_t none[] = { 0, 2, PC_LINK_DEBUG_NONE, 0 };
	static const uint8_t stopped[] = { 0, 2, PC_LINK_DEBUG_STOPPED, 5 };
	uint8_t bytes[16];
	uint8_t header[9];

	_start("debug");
	_send(header, _header(header, PC_LINK_COMMAND_DEBUG, 1, 0));
	_check((_answer(bytes, sizeof(bytes)) == 5) && (memcmp(bytes, none, 4) == 0), "with no stub");
	_check(bytes[4] == _crc(0, &bytes[2], 2), "its check");

	_core.guest = &guest;
	_guest_count = 0;
	_guest_value = 0;
	_send(header, _header(header, PC_LINK_COMMAND_DEBUG, 1, 0));
	_check((_answer(bytes, sizeof(bytes)) == 5) && (memcmp(bytes, stopped, 4) == 0) && (_guest_value == 1), "with one");

	_send((const uint8_t *)"\x03$", 2);
	_check((_guest_count == 2) && (_guest_bytes[0] == 0x03) && (_guest_bytes[1] == '$'), "its bytes");
	_works();
	_check((_core.counts.refused == 0) && (_guest_count == 2), "a command's bytes aren't its");

	_send((const uint8_t *)"$", 1);
	_send((const uint8_t *)"\x07", 1);
	__pc_link_core_quiet(&_core);
	_check(_core.counts.refused == 1, "another byte is noise");
	_works();
}

static void
_case_addresses(void)
{
	static const struct {
		uint32_t address;
		uint32_t size;
		const char *what;
	} refused[] = {
		{ PROGRAM_BASE, 32, "the running program" },
		{ AREA_BASE - 1, 2, "a byte before an area" },
		{ AREA_BASE + AREA_SIZE - 1, 2, "a byte after an area" },
		{ AREA_BASE, AREA_SIZE + 1, "a length past an area's end" },
		{ HWRAM_BASE, 4, "the vectors" },
		{ PROGRAM_BASE - 4, 4, "the stacks" },
		{ HWRAM_BASE + MB - 2, 4, "a length past high work RAM's end" },
		{ LWRAM_BASE + MB, 1, "past low work RAM" },
		{ LWRAM_BASE - 1, 2, "before low work RAM" },
		{ KEPT_BASE - 1, 2, "what is kept" },
		{ STAGING_BASE + STAGING_SIZE, 1, "the run's part of the staging" },
		{ VDP2_BASE + HALF_MB - 1, 2, "a length past VDP2 VRAM's end" },
		{ COLOR_BASE, 2, "color RAM" },
		{ FRAME_BASE, 2, "the frame buffer" },
		{ 0x25FE00A0UL, 4, "the SCU's registers" },
		{ 0xFFFFFE92UL, 1, "the cache's register" },
		{ 0x46080000UL, 4, "the purge partition" },
		{ 0, 4, "the BIOS" }
	};
	static const uint32_t sizes[] = { 0xFFFFFFFFUL, 0x80000000UL, (uint32_t)(0UL - AREA_BASE),
			(uint32_t)(0x20000000UL - AREA_BASE) };
	uint8_t bytes[4];
	uint8_t header[9];

	for (uint32_t i = 0; i < (sizeof(refused) / sizeof(refused[0])); i++) {
		_start("address");
		_check(_upload(refused[i].address, refused[i].size) == PC_LINK_STATUS_ADDRESS, refused[i].what);
		_works();
	}

	// Sizes that wrap the address's sum: the data never comes whole, and nothing is written.
	for (uint32_t i = 0; i < (sizeof(sizes) / sizeof(sizes[0])); i++) {
		_start("length");
		_send(header, _header(header, PC_LINK_COMMAND_UPLOAD, AREA_BASE, sizes[i]));
		_send(_data, 1000);
		_check(_untouched(AREA_BASE, 1000), "memory");
		__pc_link_core_quiet(&_core);
		_check(_status() == PC_LINK_STATUS_ADDRESS, "the status");
		_works();

		_start("length read");
		_check(_download(AREA_BASE, sizes[i], bytes, sizeof(bytes)) == 0, "an answer");
		_works();
	}

	_start("length read");
	_check(_download(VDP2_BASE + HALF_MB - 2, 3, bytes, sizeof(bytes)) == 0, "past VDP2 VRAM's end");
	_check(_download(COLOR_BASE + COLOR_SIZE - 2, 3, bytes, sizeof(bytes)) == 0, "past color RAM's end");
	_check(_download(FRAME_BASE - 1, 2, bytes, sizeof(bytes)) == 0, "from VDP1 VRAM into the frame buffer");
	_check(_download(0xFFFFFE00UL, 1, bytes, sizeof(bytes)) == 0, "a register");
	_check(_download(0x66000000UL, 1, bytes, sizeof(bytes)) == 0, "the address array");
	_works();
}

static int
_asset(uint32_t index, uint32_t size, uint32_t layout)
{
	_send(_message, _message_make(PC_LINK_COMMAND_ASSET, index, size, layout));

	return _status();
}

static void
_case_assets(void)
{
	uint8_t bytes[64];
	uint8_t header[9];

	_start("asset list");
	_send(header, _header(header, PC_LINK_COMMAND_INFO, 0, 0));
	static const uint8_t info[] = { 0, 8, 1, 0, 0, 2, 0, 2, 0, 0 };
	_check(_answer(bytes, sizeof(bytes)) == 11, "INFO's length");
	_check((memcmp(bytes, info, sizeof(info)) == 0) && (bytes[10] == _crc(0, &bytes[2], 8)), "INFO's bytes");

	_send(header, _header(header, PC_LINK_COMMAND_ASSET_INFO, 0, 0));
	static const uint8_t logo[] = { 0, 13, 0x12, 0x34, 0xAB, 0xCD, 0, 0, 0, LOGO_SIZE, 4, 'l', 'o', 'g', 'o' };
	_check(_answer(bytes, sizeof(bytes)) == 16, "ASSET_INFO's length");
	_check((memcmp(bytes, logo, sizeof(logo)) == 0) && (bytes[15] == _crc(0, &bytes[2], 13)), "ASSET_INFO's bytes");

	_send(header, _header(header, PC_LINK_COMMAND_ASSET_INFO, 2, 0));
	_check(_status() == PC_LINK_STATUS_ASSET, "one past the last");

	_start("asset");
	_data_make(5);
	_check(_asset(0, LOGO_SIZE, LOGO_LAYOUT) == PC_LINK_STATUS_OK, "the status");
	_check(memcmp(_logo_cells, _data, sizeof(_logo_cells)) == 0, "the first part");
	_check(memcmp(_logo_palette, &_data[40], sizeof(_logo_palette)) == 0, "the second part");
	_works();

	_start("asset refused");
	_check(_asset(2, LOGO_SIZE, LOGO_LAYOUT) == PC_LINK_STATUS_ASSET, "one it didn't register");
	_check(_asset(0, LOGO_SIZE + 4, LOGO_LAYOUT) == PC_LINK_STATUS_SIZE, "another size");
	_check(_asset(0, LOGO_SIZE, LOGO_LAYOUT + 1) == PC_LINK_STATUS_LAYOUT, "another version");
	_check(_asset(1, STAGING_SIZE + 4, 1) == PC_LINK_STATUS_ROOM, "more than the staging");
	_check(_logo_cells[0] == 0, "the asset's bytes");
	_works();

	_start("asset damaged");
	const uint32_t count = _message_make(PC_LINK_COMMAND_ASSET, 0, LOGO_SIZE, LOGO_LAYOUT);

	_message[20] ^= 0x01;
	_send(_message, count);
	_check(_status() == PC_LINK_STATUS_CHECK, "the status");
	_check(_logo_cells[0] == 0, "the asset's bytes");

	// The program gives another list with one on its way.
	_start("asset cancelled");
	(void)_message_make(PC_LINK_COMMAND_ASSET, 0, LOGO_SIZE, LOGO_LAYOUT);
	_send(_message, 30);
	__pc_link_core_cancel(&_core, PC_LINK_STATUS_ASSET);
	_send(&_message[30], count - 30);
	_check(_status() == PC_LINK_STATUS_ASSET, "the status");
	_check(_logo_cells[0] == 0, "the asset's bytes");
	_works();
}

// The bytes of a LOG's answer, whose head and check are right, or -1.
static int
_log(uint32_t position, uint32_t room, uint32_t first)
{
	static uint8_t answer[LOG_LENGTH + 10];
	uint8_t header[9];

	_send(header, _header(header, PC_LINK_COMMAND_LOG, position, room));

	const uint32_t size = _answer(answer, sizeof(answer));

	if ((size < 10) || (size > sizeof(answer))) {
		return -1;
	}

	const uint32_t count = size - 10;
	uint8_t head[9];

	(void)_header(head, 0, first, count);
	if ((memcmp(answer, head, sizeof(head)) != 0) || (answer[size - 1] != _crc(0, &answer[1], size - 2))) {
		return -1;
	}
	for (uint32_t i = 0; i < count; i++) {
		if (answer[9 + i] != _log_byte(first + i)) {
			return -1;
		}
	}

	return (int)count;
}

static void
_case_log(void)
{
	uint8_t header[9];
	uint8_t byte;

	_start("log");
	_check(_log(0, 200, 0) == 200, "as many bytes as the PC has room for");
	_check(_log(0, 200, 0) == 200, "asked again, the same");
	_check(_log(200, 1000, 200) == 300, "the rest");
	_check(_log(500, 1000, 500) == 0, "nothing more");
	_check(_log(0, 100, 500) == 0, "a PC that starts over");
	_works();

	// What isn't read is sent whole the next time.
	_start("log cut");
	_send(header, _header(header, PC_LINK_COMMAND_LOG, 0, 100));
	for (int i = 0; i < 50; i++) {
		_check(__pc_link_core_send(&_core, &byte), "an answer");
	}
	_send(header, 1);
	__pc_link_core_quiet(&_core);
	_check(_log(0, 100, 0) == 100, "the same bytes");

	_start("log absent");
	_core.text = NULL;
	_check(_log(0, 100, 0) == 0, "an answer with none");
	_works();
}

static void
_case_divisor(void)
{
	pc_link_divisor_t divisor;

	_case = "divisor";

	// Table 13.3's 28.7 MHz column (SH7604 hardware manual, p. 348) at 9600: n 0, N 22, and table 13.6's most, N 0.
	_check(__pc_link_divisor_get(28700000, 9600, &divisor) && (divisor.n == 0) && (divisor.brr == 22), "9600");
	_check(__pc_link_divisor_get(28700000, 224218, &divisor) && (divisor.n == 0) && (divisor.brr == 0) &&
	    (divisor.rate == 224218), "224218");

	// The Saturn's clocks (cpu/perf.h).
	_check(__pc_link_divisor_get(26874100, 104977, &divisor) && (divisor.brr == 1) && (divisor.rate == 104976),
	    "104977 at 26.8741 MHz");
	_check(__pc_link_divisor_get(28636400, 9600, &divisor) && (divisor.brr == 22) && (divisor.rate == 9727),
	    "9600 at 28.6364 MHz");
	_check(__pc_link_divisor_get(26874100, 9600, &divisor) && (divisor.brr == 21) && (divisor.rate == 9543),
	    "9600 at 26.8741 MHz");
	_check(!__pc_link_divisor_get(28636400, 57600, &divisor), "57600 at 28.6364 MHz, 2.9% off");
	_check(!__pc_link_divisor_get(26874100, 115200, &divisor), "115200 at 26.8741 MHz, 8.9% off");
	_check(!__pc_link_divisor_get(28636400, 115200, &divisor), "115200 at 28.6364 MHz, 2.9% off");
	_check(!__pc_link_divisor_get(28636400, 300000, &divisor), "300000");
	_check(!__pc_link_divisor_get(28636400, 0, &divisor), "0");
	_check(!__pc_link_divisor_get(28636400, 0xFFFFFFFFUL, &divisor), "the largest");
	_check(__pc_link_divisor_get(28636400, 110, &divisor) && (divisor.n == 2), "110");
}

int
main(int argc, char *argv[])
{
	(void)argc;
	(void)argv;

	_case_transfers();
	_case_execute();
	_case_straddle();
	_case_words();
	_case_damaged();
	_case_lost();
	_case_cut();
	_case_unknown();
	_case_picture();
	_case_debug();
	_case_addresses();
	_case_assets();
	_case_log();
	_case_divisor();

	printf("pc_link: %s\n", (_failed == 0) ? "ok" : "failed");

	return (_failed != 0);
}
