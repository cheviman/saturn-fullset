/**
 *    Name:         pc_link_gdb.c
 *    Description:  gdb over the PC link's line (#91): libyaul-gdbstub started from a program that has the server open, and
 *                  the line shared by both protocols
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.2.0: with the server receiving by DMA, #1081), 28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The stub (cheviman/libyaul-gdbstub, MIT) is a program of its own, linked at GDB_STUB_ADDRESS. It is copied there, given
 *    three functions for its bytes, and runs only while the CPU is stopped: in a breakpoint's or a step's TRAPA, in an
 *    exception, or where gdb's 03H found the program.
 *
 *    One line, two protocols. gdb's packets go from '$' to two digits after '#', with '+' or '-' between them, and it sends
 *    nothing but 03H while the program runs. The PC link's commands are 01H, 02H, 06H and 40H to 44H, which are none of
 *    those. So a byte that comes outside a packet says whose it is, the server goes on answering while the program is
 *    stopped, and a PC that speaks both (janus run --mcp --port) needs no other line. gdb alone works as on any serial port.
 *
 *    A breakpoint is a TRAPA the stub writes over the program's instruction, and the stub keeps that instruction to itself.
 *    So the ones gdb asks for are written down here too as their packets go by, and are taken out when gdb can't any more:
 *    at its detach and its kill, when another gdb connects, and at pc_link_close() (#1091).
 *
 *    //? A line that drops, or a gdb that dies, is not seen: the SCI has TxD, RxD and SCK, and no carrier to lose (SH7604
 *    hardware manual, table 13.1, p. 334). The breakpoints stay, the program stops at the next one and waits, and they go
 *    when a gdb connects. No time is given after which gdb is taken for gone.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/instructions.h>
#include <cpu/intc.h>
#include <cpu/map.h>

#include <mm/lwram-internal.h>

#include "pc_link-internal.h"

// The fork's gdbstub.x and gdbstub.h: where it is linked, and how much it may take with its .bss.
#define GDB_STUB_ADDRESS	0x202FE000UL
#define GDB_STUB_ROOM		0x00002000UL

#define CACHED(address)		((address) & ~0xE0000000UL)

// gdbstub_t's version, BCD in its three low bytes: 1.1.0 is the first with setup and interrupt.
#define GDB_STUB_VERSION_MAJOR(v)	(((v) >> 16) & 0xFF)
#define GDB_STUB_VERSION_MINOR(v)	(((v) >> 8) & 0xFF)

// gdb's remote serial protocol: "$data#hh", "+" and "-", and 03H for a stop.
#define PACKET_START		'$'
#define PACKET_END		'#'
#define PACKET_CHECK_DIGITS	2
#define PACKET_TAKEN		'+'
#define STOP			0x03

// The packet the stub says a stop with, "$S05#B8": how long, and where its signal is.
#define SAID_LENGTH		7
#define SAID_SIGNAL		2

// The stub's TRAPA: C3H and the vector (SH-2 programming manual, TRAPA #imm).
#define PLANTED_TRAPA		(0xC300 | PC_LINK_GDB_TRAPA_VECTOR)
// The stub's breakpoints (its sh2.c's MEMB of 16).
#define PLANTED_MAX		16
// What is kept of a packet: "Z0,aaaaaaaa,k" is the longest one read.
#define PACKET_TEXT_MAX		16

typedef struct planted {
	uint32_t address;	// as gdb gave it, partition and all: the stub knows it by that
	uint16_t instruction;
} planted_t;

typedef struct gdb_device {
	void (*init)(void);
	uint8_t (*byte_read)(void);
	void (*byte_write)(uint8_t value);
} gdb_device_t;

typedef struct gdb_stub {
	uint32_t version;
	void (*init)(void);		// setup, and a stop
	gdb_device_t *device;
	void (*interrupt)(void);	// the entry of a stop that no TRAPA made
	void (*setup)(void);		// the exceptions' vectors, and no stop
} gdb_stub_t;

// The vectors the stub takes (its sh2.c).
static const uint8_t _vectors[] = {
	CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION, CPU_INTC_INTERRUPT_ILLEGAL_SLOT, CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,
	CPU_INTC_INTERRUPT_DMA_ADDRESS_ERROR, PC_LINK_GDB_TRAPA_VECTOR
};

#define VECTORS_COUNT		(sizeof(_vectors) / sizeof(_vectors[0]))

typedef enum state {
	STATE_NONE,	// not started
	STATE_RUNNING,
	STATE_STOPPED,	// the stub has the CPU, and reads packets
	STATE_RESUMING,	// a packet that lets the program go on has come: the '+' for it is still to go
	STATE_LEAVING	// gdb's detach: the program goes on after its "OK" is taken
} state_t;

// The interrupt's entry reads it (pc_link_gdb_entry.sx).
void (*__pc_link_gdb_interrupt)(void) __used;
// And the slave's TRAPA: what its vector had.
cpu_intc_ihr_t __pc_link_gdb_slave_before __used;

static volatile state_t _state;
static cpu_intc_ihr_t _before[VECTORS_COUNT];

// Set as the byte that asks for it comes, in the receive interrupt.
static volatile bool _stop_asked;
// The one that asks is a gdb that has just come: it sends packets, and doesn't wait for a stop's.
static volatile bool _coming;
// The packet's start that came with it, for the stub to read; 0 for none.
static volatile uint8_t _early;

// The PC asks for the state (PC_LINK_COMMAND_DEBUG) and wants no packet it didn't ask for.
static bool _quiet;
// The stop's packet: how much of it has been said, its signal, whether it goes to the PC, and whether its '+' is made here.
static uint8_t _said;
static uint8_t _signal;
static bool _said_kept;
static bool _taken;

// Where the PC's packets are: inside one, its first byte, and the digits still to come.
static bool _packet;
static uint8_t _packet_kind;
static uint8_t _check_left;
// Its bytes, the first ones, their sum, and the sum its digits say.
static char _text[PACKET_TEXT_MAX];
static uint8_t _text_length;
static uint8_t _sum;
static uint8_t _sum_said;
// It is a kill, which the stub is given as a continue.
static bool _killed;

static planted_t _planted[PLANTED_MAX];
static uint32_t _planted_count;

// gdb_stub_t's, to empty the stub's own list of breakpoints.
static void (*_stub_setup)(void);

static uint8_t
_nibble(uint8_t digit)
{
	return (digit <= '9') ? (digit - '0') : ((digit & 0x0F) + 9);
}

static void
_device_init(void)
{
	_packet = false;
	_check_left = 0;
	_taken = false;
}

// A packet's first byte has been read.
static void
_packet_start(void)
{
	_packet = true;
	_packet_kind = 0;
	_text_length = 0;
	_sum = 0;
	_sum_said = 0;
	_killed = false;
}

// A byte of a packet, and what the stub is to read of it.
//
// gdb's kill would leave the stub in a loop for good and the program dead with it (__gdb_kill()): the stub reads a
// continue instead, and its check's digits to go with it.
static uint8_t
_packet_byte(uint8_t byte)
{
	if ((_packet_kind == 0) && (byte == 'k')) {
		_packet_kind = 'c';
		_killed = true;
	} else if (_packet_kind == 0) {
		_packet_kind = byte;
	}

	if (_text_length < PACKET_TEXT_MAX) {
		_text[_text_length] = (char)byte;
	}
	if (_text_length < UINT8_MAX) {
		_text_length++;
	}
	_sum += byte & 0x7F;

	return _killed ? 'c' : byte;
}

// A digit of the check, the high one first.
static uint8_t
_packet_digit(uint8_t byte)
{
	const bool high = (_check_left == PACKET_CHECK_DIGITS);

	_sum_said = (uint8_t)((_sum_said << 4) | _nibble(byte & 0x7F));

	if (!_killed) {
		return byte;
	}

	// 'c' is 63H. With a digit of the kill's own 6BH wrong, one that 63H doesn't have, so the stub asks again.
	if (high) {
		return (_nibble(byte & 0x7F) == 0x6) ? '6' : '0';
	}

	return (_nibble(byte & 0x7F) == 0xB) ? '3' : '0';
}

// Partitions 0 and 1, the cached and the cache-through names of the same memory (SH7604 hardware manual, table 8.2).
static bool
_in_memory(uint32_t address)
{
	return ((address >> 29) <= 1);
}

static volatile uint16_t *
_through(uint32_t address)
{
	return (volatile uint16_t *)(_in_memory(address) ? (CPU_CACHE_THROUGH | address) : address);
}

// The master's line. The slave's can't be purged from here: its own TRAPA does it (pc_link_gdb_entry.sx).
static void
_purge(uint32_t address)
{
	if (_in_memory(address)) {
		cpu_cache_line_purge((void *)address);
	}
}

static uint32_t
_planted_find(uint32_t address)
{
	uint32_t i = 0;

	while ((i < _planted_count) && (_planted[i].address != address)) {
		i++;
	}

	return i;
}

// The last one first, so two names of one address leave the program's instruction. Where the TRAPA isn't any more, the
// stub has put the instruction back (it does at the one that stopped the program) or other code has been loaded over it,
// which is left as it is.
//
//? Code loaded over one with a TRAPA #32 at that very address is taken for the breakpoint.
static void
_planted_remove_all(void)
{
	while (_planted_count != 0) {
		const planted_t * const planted = &_planted[--_planted_count];
		volatile uint16_t * const place = _through(planted->address);

		if (*place == PLANTED_TRAPA) {
			*place = planted->instruction;
		}

		_purge(planted->address);
	}
}

// Z0 or z0, before the stub does it: what it is about to write over, or one it takes back. Its own removal writes what it
// kept whatever is there now.
//
// The line goes from the master's cache first: a breakpoint by the cache-through name writes past the cache, which would
// go on running what it had.
static void
_planted_note(bool insert)
{
	// "Z0,addr,kind": software breakpoints, the only ones the stub takes.
	if ((_text_length < 4) || (_text[1] != '0') || (_text[2] != ',')) {
		return;
	}

	uint32_t address = 0;

	for (uint32_t i = 3; (i < _text_length) && (i < PACKET_TEXT_MAX) && (_text[i] != ','); i++) {
		address = (address << 4) | _nibble((uint8_t)_text[i]);
	}

	// The stub refuses 0; an odd one is no instruction's.
	if ((address == 0) || ((address & 1) != 0)) {
		return;
	}

	const uint32_t at = _planted_find(address);

	if (insert) {
		// One it has already is left as it was, and so is what was kept of it.
		if ((at == _planted_count) && (_planted_count < PLANTED_MAX)) {
			_planted[at].address = address;
			_planted[at].instruction = *_through(address);
			_planted_count++;
		}
	} else if (at < _planted_count) {
		_planted_count--;

		for (uint32_t i = at; i < _planted_count; i++) {
			_planted[i] = _planted[i + 1];
		}
	}

	_purge(address);
}

// The gdb that planted them isn't going to take them out: they go, and the stub's list with them, or it would take one
// asked for at the same address for one it has.
static void
_planted_abandon(void)
{
	_planted_remove_all();
	_stub_setup();
}

// The packet is whole: whether the stub leaves the CPU to the program after it.
static void
_packet_end(void)
{
	// The stub asks again for one that came damaged.
	const bool good = (_sum == _sum_said);

	if (good) {
		if ((_packet_kind == 'Z') || (_packet_kind == 'z')) {
			_planted_note(_packet_kind == 'Z');
		} else if ((_packet_kind == 'D') || _killed ||
		    // Only a gdb that has just connected asks this.
		    ((_text_length >= 10) && (memcmp(_text, "qSupported", 10) == 0))) {
			_planted_abandon();
		}
	}

	switch (_packet_kind) {
	case 'c':
	case 'C':
	case 's':
	case 'S':
		_state = STATE_RESUMING;
		break;
	case 'D':
		_state = STATE_LEAVING;
		break;
	case 'q':
		// Only gdb itself asks these: it waits for the stops.
		_quiet = false;
		break;
	default:
		break;
	}
}

static uint8_t
_device_byte_read(void)
{
	if (_taken) {
		_taken = false;
		return PACKET_TAKEN;
	}

	while (true) {
		const uint8_t early = _early;
		const uint8_t byte = (early != 0) ? early : __pc_link_line_take();

		_early = 0;

		if (_packet) {
			if (byte == PACKET_END) {
				_packet = false;
				_check_left = PACKET_CHECK_DIGITS;
				return byte;
			}
			return _packet_byte(byte);
		}

		if (_check_left != 0) {
			const uint8_t digit = _packet_digit(byte);

			_check_left--;
			if (_check_left == 0) {
				_packet_end();
			}
			return digit;
		}

		if (byte == PACKET_START) {
			_packet_start();
			return byte;
		}

		// Between two packets: one of the server's commands is done whole before the stub sees another byte.
		if (__pc_link_line_command(byte)) {
			continue;
		}

		if ((byte == PACKET_TAKEN) && (_state == STATE_LEAVING)) {
			_state = STATE_RUNNING;
		}

		return byte;
	}
}

static void
_device_byte_write(uint8_t value)
{
	if (_state == STATE_RUNNING) {
		// The program has just stopped, and this is the packet that says it.
		_state = STATE_STOPPED;
		_said = 0;
		_said_kept = _quiet || _coming;
		_coming = false;
		_packet = false;
		_check_left = 0;
	}

	if (_said < SAID_LENGTH) {
		if (_said == SAID_SIGNAL) {
			_signal = (uint8_t)(_nibble(value) << 4);
		} else if (_said == (SAID_SIGNAL + 1)) {
			_signal |= _nibble(value);
		}
		_said++;

		if (_said_kept) {
			_taken = (_said == SAID_LENGTH);
			return;
		}
	}

	if (_state == STATE_RESUMING) {
		// Or '-': the packet came damaged, and the PC sends it again.
		_state = (value == PACKET_TAKEN) ? STATE_RUNNING : STATE_STOPPED;
	}

	__pc_link_line_put(value);
}

// In the receive interrupt, or in pc_link_poll(): a byte that starts no command of the server's.
static bool
_byte_take(uint8_t byte)
{
	switch (byte) {
	case STOP:
		break;
	case PACKET_START:
		_early = byte;
		// Falls through
	case PACKET_TAKEN:
		// gdb sends a '+' and its first packet as it connects, to a target it takes for stopped.
		_coming = true;
		_quiet = false;
		break;
	default:
		return false;
	}

	_stop_asked = true;

	return true;
}

// pc_link_gdb_entry.sx's: true for a stop.
bool __used
__pc_link_gdb_receive(void)
{
	__pc_link_receive();

	const bool stop = _stop_asked;

	_stop_asked = false;

	return stop;
}

static bool
_stopping(void)
{
	return _stop_asked;
}

// With PC_LINK_RECEIVE_POLL and PC_LINK_RECEIVE_DMA no interrupt sees the byte: the program stops here.
static void
_polled(void)
{
	if (_stop_asked) {
		_stop_asked = false;
		cpu_instr_trapa(PC_LINK_GDB_TRAPA_VECTOR);
	}
}

static uint16_t
_debug(uint32_t value)
{
	_quiet = (value != 0);

	return (_state == STATE_RUNNING) ? (uint16_t)(PC_LINK_DEBUG_RUNNING << 8)
	    : (uint16_t)((PC_LINK_DEBUG_STOPPED << 8) | _signal);
}

// pc_link_close()'s: with no line the stub would wait for gdb for good, so the breakpoints go, and what stops the program
// from here on is what did before it. The slave's vector stays, for the lines it may still have.
static void
_closed(void)
{
	_planted_remove_all();
	_state = STATE_NONE;

	for (uint32_t i = 0; i < VECTORS_COUNT; i++) {
		cpu_intc_ihr_set(_vectors[i], _before[i]);
	}
}

static const pc_link_guest_t _guest = {
	.byte = _byte_take,
	.polled = _polled,
	.stopping = _stopping,
	.closed = _closed,
	.debug = _debug,
	.receive_entry = __pc_link_gdb_receive_entry
};

// The end of low work RAM is the stub's: lwram.c's heap, made at the first allocation, stops there.
uint32_t __used
__lwram_top_taken_get(void)
{
	return (_state != STATE_NONE) ? CACHED(GDB_STUB_ADDRESS) : 0;
}

pc_link_result_t
pc_link_gdb_start(const void *stub, uint32_t size)
{
	gdb_stub_t * const placed = (gdb_stub_t *)GDB_STUB_ADDRESS;

	if (cpu_dual_executor_get() != CPU_MASTER) {
		return PC_LINK_ERROR_CPU;
	}

	if (pc_link_rate_get() == 0) {
		return PC_LINK_ERROR_CLOSED;
	}

	if (_state != STATE_NONE) {
		return PC_LINK_OK;
	}

	uint32_t version = 0;

	if ((stub != NULL) && (size >= sizeof(gdb_stub_t)) && (size <= GDB_STUB_ROOM)) {
		(void)memcpy(&version, stub, sizeof(version));
	}

	if ((GDB_STUB_VERSION_MAJOR(version) != 1) || (GDB_STUB_VERSION_MINOR(version) < 1)) {
		return PC_LINK_ERROR_STUB;
	}

	if (!__pc_link_keep(CACHED(GDB_STUB_ADDRESS), GDB_STUB_ROOM)) {
		return PC_LINK_ERROR_MEMORY;
	}

	// Nothing clears its .bss, which is past the binary's end.
	(void)memset(placed, 0, GDB_STUB_ROOM);
	(void)memcpy(placed, stub, size);

	placed->device->init = _device_init;
	placed->device->byte_read = _device_byte_read;
	placed->device->byte_write = _device_byte_write;

	__pc_link_gdb_interrupt = placed->interrupt;

	for (uint32_t i = 0; i < VECTORS_COUNT; i++) {
		_before[i] = cpu_intc_ihr_get(_vectors[i]);
	}

	_stop_asked = false;
	_coming = false;
	_early = 0;
	_quiet = false;
	_said = SAID_LENGTH;
	_signal = 0;
	_planted_count = 0;
	_stub_setup = placed->setup;
	_state = STATE_RUNNING;

	placed->setup();

	const cpu_intc_interrupt_t slave_vector = CPU_INTC_INTERRUPT_SLAVE_BASE + PC_LINK_GDB_TRAPA_VECTOR;
	const cpu_intc_ihr_t slave_before = cpu_intc_ihr_get(slave_vector);

	// It is there already after a close and a start.
	if (slave_before != __pc_link_gdb_slave_trapa) {
		__pc_link_gdb_slave_before = slave_before;
		cpu_intc_ihr_set(slave_vector, __pc_link_gdb_slave_trapa);
	}

	__pc_link_guest_set(&_guest);

	return PC_LINK_OK;
}

void
pc_link_gdb_break(void)
{
	if (_state != STATE_NONE) {
		cpu_instr_trapa(PC_LINK_GDB_TRAPA_VECTOR);
	}
}
