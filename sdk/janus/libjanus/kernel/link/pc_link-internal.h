/**
 *    Name:         pc_link-internal.h
 *    Description:  The PC link's protocol apart from the SCI (#1076): a byte in, a byte out, what the program has to
 *                  finish. It touches no register, so tests/pc_link builds it on the PC against libssusb's own client
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: 45H, the picture, #1090)
 *    Author:       Sebastian Toyos
 *
 *    pc_link.c drives it: __pc_link_core_receive() and __pc_link_core_send() in the SCI's interrupts, the rest in the
 *    program's loop with those masked.
 */

#ifndef _KERNEL_LINK_PC_LINK_INTERNAL_H_
#define _KERNEL_LINK_PC_LINK_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "pc_link.h"

// Where the bytes of an address are written and read: the cache-through partition (SH7604 hardware manual, table 8.2,
// p. 216), so nothing the interrupt does touches the lines the program has in the cache. The PC's tests give their own
// memory.
#ifdef PC_LINK_HOST
extern uint8_t *pc_link_host_at(uint32_t address);
extern uint8_t pc_link_host_word_byte(const uint8_t *place);
#define PC_LINK_AT(address)	pc_link_host_at(address)
#define PC_LINK_WORD_BYTE(place)	pc_link_host_word_byte(place)
#else
#define PC_LINK_AT(address)	((uint8_t *)(0x20000000UL | (address)))
// A byte of a memory read by words: the word it is in, the high byte at the even address.
#define PC_LINK_WORD_BYTE(place) \
	((uint8_t)(*(const volatile uint16_t *)((uintptr_t)(place) & ~(uintptr_t)1) >> ((((uintptr_t)(place) & 1) != 0) ? 0 : 8)))
#endif

// The commands. 1 to 6 are the USB cartridge's, as libssusb's drivers/cart_commands.c names them. It sends 1, 2 and 6;
//? what 3, 4 and 5 (execute, get buffer address, copy and execute) carry isn't written in anything read, so they are
// answered as any unknown one. The others are ours, away from antime's.
#define PC_LINK_COMMAND_DOWNLOAD	0x01
#define PC_LINK_COMMAND_UPLOAD		0x02
#define PC_LINK_COMMAND_EXECUTE		0x06
#define PC_LINK_COMMAND_INFO		0x40
#define PC_LINK_COMMAND_ASSET_INFO	0x41
#define PC_LINK_COMMAND_ASSET		0x42
#define PC_LINK_COMMAND_LOG		0x43
#define PC_LINK_COMMAND_DEBUG		0x44
#define PC_LINK_COMMAND_PICTURE		0x45

// A command's bytes, then an address and a size, high byte first, and for EXECUTE and ASSET a word more.
#define PC_LINK_HEADER_SHORT		9
#define PC_LINK_HEADER_LONG		13

// The answer to a command that sends data: 0, or why not. libssusb takes any but 0 for "corrupted data".
#define PC_LINK_STATUS_OK		0
#define PC_LINK_STATUS_CHECK		1	// the check of what came isn't what the PC sent
#define PC_LINK_STATUS_LINE		2	// a character was lost, or the rest never came
#define PC_LINK_STATUS_ADDRESS		3	// not memory the PC may write
#define PC_LINK_STATUS_ROOM		4	// more than the staging buffer takes
#define PC_LINK_STATUS_ASSET		5	// the program registered no such asset
#define PC_LINK_STATUS_SIZE		6	// the asset has another size in the program
#define PC_LINK_STATUS_LAYOUT		7	// the program was built from another version of the asset
#define PC_LINK_STATUS_ARGUMENT		8	// a word of the command this server doesn't know

// What INFO says: this, the count of assets and the staging buffer's room for one.
#define PC_LINK_VERSION			1

#define PC_LINK_NAME_MAX		47
// The answers of INFO and ASSET_INFO: a status, how many bytes follow, those bytes and their check.
#define PC_LINK_REPLY_MAX		(2 + 8 + 1 + PC_LINK_NAME_MAX + 1)

// DEBUG's answer: this, and the signal of the stop.
#define PC_LINK_DEBUG_NONE		0	// no pc_link_gdb_start()
#define PC_LINK_DEBUG_RUNNING		1
#define PC_LINK_DEBUG_STOPPED		2

// How long without a byte ends PICTURE's hold: a PC that reads a picture sends one command after another, and one that
// died must not leave the program standing.
#define PC_LINK_HOLD_MS		5000

// The TRAPA gdb's stub plants (cheviman/libyaul-gdbstub, sh2.c).
#define PC_LINK_GDB_TRAPA_VECTOR	32

// Areas nothing the PC sends may land on, as addresses with the partition's bits off, beside the running program's high
// work RAM: in low work RAM its heap, its sections, both CPUs' stacks and main's, the log's bytes and
// gdb's stub; and the staging buffer.
#define PC_LINK_KEPT_MAX		8

typedef struct pc_link_range {
	uint32_t start;
	uint32_t end;
} pc_link_range_t;

// Where LOG's bytes are, by position: a count of them that only goes up. cpu_sci_tx.c's, or a test's own.
typedef struct pc_link_text {
	// The PC has what is before position. How many bytes the answer has, room at most, and the first one's position.
	uint32_t (*start)(uint32_t position, uint32_t room, uint32_t *first);
	uint8_t (*byte)(uint32_t position);
} pc_link_text_t;

// Another protocol on the server's line: gdb's (pc_link_gdb.c).
typedef struct pc_link_guest {
	// A byte that starts no command. In the receive interrupt: whether it is this one's.
	bool (*byte)(uint8_t byte);
	// pc_link_poll() has read the line itself.
	void (*polled)(void);
	// The server is closing.
	void (*closed)(void);
	// DEBUG's answer to its value: the state, and in the low byte the signal.
	uint16_t (*debug)(uint32_t value);
	// RXI's and ERI's handler in place of the server's own, whose work is __pc_link_receive().
	void (*receive_entry)(void);
} pc_link_guest_t;

typedef enum pc_link_state {
	PC_LINK_STATE_IDLE,	// the next byte is a command
	PC_LINK_STATE_HEADER,	// its address, size and word
	PC_LINK_STATE_BODY,	// its data
	PC_LINK_STATE_CHECK,	// the data's check
	PC_LINK_STATE_DISCARD,	// the data of a command refused, counted so its answer comes when the PC reads it
	PC_LINK_STATE_NOISE,	// out of step: everything, until the line is quiet
	PC_LINK_STATE_DONE,	// all of it is here: the program's loop finishes it
	PC_LINK_STATE_SEND,	// the answer goes out
	PC_LINK_STATE_RUN	// the answer to EXECUTE has gone: the program's loop runs it
} pc_link_state_t;

typedef struct pc_link_core {
	// Set once, before the first byte.
	pc_link_range_t own;	// the running program's high work RAM: what an EXECUTE stages
	pc_link_range_t kept[PC_LINK_KEPT_MAX];
	uint32_t kept_count;
	uint32_t staging;	// its address, partition bits off; its bytes, the run's part out
	uint32_t staging_size;
	const pc_link_area_t *areas;
	uint32_t areas_count;
	const pc_link_asset_t * const *assets;
	uint32_t assets_count;
	const pc_link_text_t *text;
	const pc_link_guest_t *guest;	// NULL for none
	uint32_t registers;	// the VDP2 registers' copy that PICTURE says, partition bits off; 0 for none

	pc_link_state_t state;
	uint8_t command;
	uint8_t reason;		// the answer a DISCARD or a NOISE ends in; 0 for none
	uint8_t check;		// of the data so far
	uint8_t header[PC_LINK_HEADER_LONG];
	uint8_t header_count;
	uint32_t address;	// the command's, partition bits off
	uint32_t entry;		// as the PC wrote it
	uint32_t size;
	uint32_t left;		// of the data, or of what is thrown away
	uint8_t *place;		// where the next byte goes, or comes from
	uint32_t piece;		// until the place changes
	uint32_t next;		// the address of the piece after this one, or LOG's next position

	// What is staged of an EXECUTE; 0 bytes for none.
	uint32_t staged_address;
	uint32_t staged_from;
	uint32_t staged_size;

	uint8_t reply[PC_LINK_REPLY_MAX];
	uint8_t reply_count;
	uint8_t reply_at;
	bool words;		// the download's memory is read by words
	bool check_follows;	// after the reply and left bytes of data, their check

	bool hold;		// PICTURE asked that the program stand still in its loop
	bool held;		// and it does
	uint32_t received;	// every character, so that the loop sees when the line is quiet
	pc_link_counts_t counts;
} pc_link_core_t;

// The SCI's divisor for a rate, and how far off it is.
typedef struct pc_link_divisor {
	uint8_t n;		// SMR's CKS1-0
	uint8_t brr;
	uint32_t rate;		// what it really gives
} pc_link_divisor_t;

// False when no divisor is near enough.
extern bool __pc_link_divisor_get(uint32_t clock_hz, uint32_t rate, pc_link_divisor_t *divisor);

extern uint8_t __pc_link_check(uint8_t check, uint8_t byte);

// The fields of the first group are set by the caller; this sets the rest.
extern void __pc_link_core_init(pc_link_core_t *core);

extern void __pc_link_core_receive(pc_link_core_t *core, uint8_t byte);
// Whether a command starts with it.
extern bool __pc_link_core_command(uint8_t byte);
// A character was lost.
extern void __pc_link_core_lost(pc_link_core_t *core);
// Nothing has come for PC_LINK_QUIET_MS.
extern void __pc_link_core_quiet(pc_link_core_t *core);
// The next byte to send; false when there is none.
extern bool __pc_link_core_send(pc_link_core_t *core, uint8_t *byte);
// The command on the line isn't to be done any more: what is left of it is thrown away, and then this answer.
extern void __pc_link_core_cancel(pc_link_core_t *core, uint8_t status);
// A DONE ASSET's data from the staging buffer to the asset's parts.
extern void __pc_link_core_asset_put(const pc_link_core_t *core);
// The loop has finished a DONE command.
extern void __pc_link_core_answer(pc_link_core_t *core, uint8_t status);

// Whether a quiet line means something in this state.
static inline bool
__pc_link_core_waiting(const pc_link_core_t *core)
{
	return ((core->state >= PC_LINK_STATE_HEADER) && (core->state <= PC_LINK_STATE_NOISE));
}

// How long without a byte ends a command that is still expecting some. libssusb gives up 5 seconds after the last byte
// that moved, so the answer comes while the PC still waits for one, and a PC that stops for a moment between two pieces
// of a file isn't cut: what came after would be read as commands.
#define PC_LINK_QUIET_MS		2000

// Stops what the running program started, copies what is staged and starts the new program (pc_link_run.c).
extern void __pc_link_run(const pc_link_core_t *core) __noreturn;

// pc_link.c's, for the guest (pc_link_gdb.c).

// The receive interrupt's work.
extern void __pc_link_receive(void);
// Memory nothing the PC sends may land on from here on; false when part of it is already another's, or the server's list is
// full.
extern bool __pc_link_keep(uint32_t start, uint32_t size);
// Until the server closes.
extern void __pc_link_guest_set(const pc_link_guest_t *guest);
// These three with the program stopped and every interrupt masked, by polling. What the server had on the line is finished
// first. The next byte, waited for; 0 in place of one that was lost.
extern uint8_t __pc_link_line_take(void);
// Whether byte starts a command, which is then done whole, its answer too.
extern bool __pc_link_line_command(uint8_t byte);
extern void __pc_link_line_put(uint8_t byte);

// pc_link_gdb_entry.sx's.
extern void __pc_link_gdb_receive_entry(void);
extern void __pc_link_gdb_slave_trapa(void);

#endif /* !_KERNEL_LINK_PC_LINK_INTERNAL_H_ */
