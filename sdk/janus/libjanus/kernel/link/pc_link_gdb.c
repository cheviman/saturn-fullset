/**
 *    Name:         pc_link_gdb.c
 *    Description:  gdb over the PC link's line (#91): libyaul-gdbstub started from a program that has the server open, and
 *                  the line shared by both protocols
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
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
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/instructions.h>
#include <cpu/intc.h>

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

static void
_device_init(void)
{
	_packet = false;
	_check_left = 0;
	_taken = false;
}

static uint8_t
_nibble(uint8_t digit)
{
	return (digit <= '9') ? (digit - '0') : ((digit & 0x0F) + 9);
}

// The packet is whole: whether the stub leaves the CPU to the program after it.
static void
_packet_end(void)
{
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
			} else if (_packet_kind == 0) {
				_packet_kind = byte;
			}
			return byte;
		}

		if (_check_left != 0) {
			_check_left--;
			if (_check_left == 0) {
				_packet_end();
			}
			return byte;
		}

		if (byte == PACKET_START) {
			_packet = true;
			_packet_kind = 0;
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

// With PC_LINK_RECEIVE_POLL no interrupt sees the byte: the program stops here.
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

// pc_link_close()'s: with no line the stub would wait for gdb for good, so what stops the program from here on is what
// did before it.
//
// //? A breakpoint still in the program's code is gdb's to take away before: its TRAPA would find the vector of before.
static void
_closed(void)
{
	_state = STATE_NONE;

	for (uint32_t i = 0; i < VECTORS_COUNT; i++) {
		cpu_intc_ihr_set(_vectors[i], _before[i]);
	}
}

static const pc_link_guest_t _guest = {
	.byte = _byte_take,
	.polled = _polled,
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
	_state = STATE_RUNNING;

	placed->setup();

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
