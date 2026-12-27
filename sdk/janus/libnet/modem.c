/**
 *    Name:         modem.c
 *    Description:  The NetLink modem in the cartridge slot as a line of bytes (cheviman/saturn-chevoz#355, #47): its 16550
 *                  UART, its power, its interrupt, and the calls made with AT commands
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    **It has run on the native emulator only, whose modem is made from the same public sources as this driver.** No console
 *    has run it. Sega publishes no manual of the modem. What is public, third parties' own code and notes (facts only):
 *      - "Yabause": yabause/src/netlink.c (github.com/Yabause/yabause): the UART's eight registers at 0x25895001, one every
 *        4 bytes, in the 16550's order; its interrupt the SCU's external 12; a write to 0x2582503D.
 *      - "joengine": johannes-fetz/joengine PR #119, jo/modem_hw.h (MIT), tried on a console by its author: the same
 *        registers; powered by the SMPC; 0xFF to 0x2582503D after each access, needed on a console; a Rockwell L39
 *        controller, its AT commands and result codes; the divisors, 115200 / rate.
 *      - "saturn-libs": R11/saturn-libs, saturn-io/include/saturn_io/uart.h (MIT): the SMPC's commands 0AH (on) and 0BH
 *        (off), after CyberWarriorX on SegaXtreme; vector 5CH.
 *    The UART is the PC16550D's (National Semiconductor / TI data sheet): its registers, FIFOs and interrupts. The SCU's
 *    interrupts and their acknowledge are the SCU User's Manual's (ST-097-R5).
 *
 *    THE LINE. The UART interrupts and two buffers fill and empty. RTS is lowered while the receive buffer is nearly full,
 *    and the modem holds what it has (AT&K3), so a program late with net_poll() loses nothing. net_poll() looks at the UART
 *    too, so that the line goes on even if an interrupt is lost.
 */

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <scu/ic.h>
#include <scu/map.h>
#include <smpc/smc.h>

#include "net-internal.h"

// The UART's registers (PC16550D, "Registers"), where Yabause, joengine and saturn-libs have them: every 4 bytes.
#define UART(reg)		(*(volatile uint8_t *)(0x25895001UL + ((reg) * 4)))
#define UART_RBR_THR_DLL		0
#define UART_IER_DLM			1
#define UART_IIR_FCR			2
#define UART_LCR			3
#define UART_MCR			4
#define UART_LSR			5
#define UART_MSR			6
#define UART_SCR			7

// joengine writes this after each access and says a console needs it; what takes it isn't known.
#define STROBE			(*(volatile uint8_t *)0x2582503DUL)

// saturn-libs's and joengine's, not among ST-169-R1's commands.
#define SMPC_NETLINK_ON		0x0A
#define SMPC_NETLINK_OFF	0x0B

#define IER_RECEIVE		0x01
#define IER_SEND		0x02
#define IER_LINE		0x04
#define IER_MODEM		0x08
#define IIR_NONE		0x01
// FIFOs on and emptied, the receive interrupt at 8 of its 16 bytes.
#define FCR_VALUE		0x87
#define LCR_8N1			0x03
#define LCR_DIVISOR		0x80
#define MCR_DTR			0x01
#define MCR_RTS			0x02
// Gates the interrupt on a PC's board; the programs in the sources set it. //? Whether this board does.
#define MCR_OUT2		0x08
#define LSR_DATA		0x01
#define LSR_OVERRUN		0x02
#define LSR_THRE		0x20
#define MSR_CTS			0x10
#define MSR_CARRIER		0x80

#define UART_CLOCK_RATE		115200UL
#define FIFO_SIZE		16

// SCU User's Manual: the A-Bus's interrupts are masked by IMS's bit 15, and after one is accepted no other is until the
// program writes 1 to AIACK (25FE00A8H, p. 61). //? The CD block's external interrupts share both.
#define AIACK_VALID		1UL

#define MASK_ALL		15

// Powers of two.
#define RECEIVE_SIZE		2048
#define RECEIVE_MASK		(RECEIVE_SIZE - 1)
#define SEND_SIZE		1024
#define SEND_MASK		(SEND_SIZE - 1)
// RTS is lowered with less room than this, and raised again with half the buffer free.
#define RECEIVE_ROOM		256

// What an interrupt may do before it gives up: with no modem every register reads the same, a pending interrupt for ever.
#define SERVICE_PASSES		32

#define LINE_SIZE		64
#define NUMBER_SIZE_MAX		40

// How long the modem is waited for, ms. //? A console's modem may need other times: none has been measured.
#define PROBE_MS		1000	// to answer after its power is on
#define COMMAND_MS		3000	// a command's result
#define DIAL_MS			60000	// a call's: S7, the wait for the carrier, is 50 s
#define DTR_MS			200	// DTR low for longer than S25's 50 ms
#define HANGUP_MS		2000	// the carrier to go after DTR
#define GUARD_MS		1200	// S12's second of silence around +++
#define INIT_TRIES		3

typedef enum step {
	STEP_IDLE,
	STEP_RESET,		// ATZ sent
	STEP_SETTINGS,		// the settings sent
	STEP_DIAL,		// ATD or ATA sent
	STEP_ABORT,		// a character sent to abort a dial
	STEP_DTR,		// DTR low
	STEP_GUARD_BEFORE,	// silence before +++
	STEP_GUARD_AFTER,	// +++ sent
	STEP_ATH		// ATH0 sent
} step_t;

static bool _open;
static net_modem_state_t _state;
static net_modem_result_t _result;
static uint32_t _rate;
static net_modem_counts_t _counts;
static step_t _step;
static uint32_t _since_ms;
static uint32_t _limit_ms;
static uint32_t _tries;
// The call's bytes go to the program's read(); until the next call, so what came before the carrier fell is read.
static bool _data;

static uint8_t _ims_before;
static scu_ic_ihr_t _ihr_before;

static volatile uint8_t _msr;
static uint8_t _ier;
static uint8_t _mcr;
// The interrupt writes the head and the program the tail of what comes, and the other way round of what goes.
static uint8_t _receive[RECEIVE_SIZE];
static volatile uint32_t _receive_head;
static volatile uint32_t _receive_tail;
static uint8_t _send[SEND_SIZE];
static volatile uint32_t _send_head;
static volatile uint32_t _send_tail;

static char _line[LINE_SIZE];
static uint32_t _line_size;

static uint8_t
_in(uint32_t reg)
{
	const uint8_t value = UART(reg);

	STROBE = 0xFF;

	return value;
}

static void
_out(uint32_t reg, uint8_t value)
{
	UART(reg) = value;
	STROBE = 0xFF;
}

static void
_drain(void)
{
	for (uint32_t i = 0; i < (2 * FIFO_SIZE); i++) {
		const uint8_t lsr = _in(UART_LSR);

		if ((lsr & LSR_OVERRUN) != 0) {
			_counts.overruns++;
		}
		if ((lsr & LSR_DATA) == 0) {
			break;
		}

		const uint8_t byte = _in(UART_RBR_THR_DLL);
		const uint32_t head = _receive_head;

		if ((head - _receive_tail) < RECEIVE_SIZE) {
			_receive[head & RECEIVE_MASK] = byte;
			_receive_head = head + 1;
		} else {
			_counts.full++;
		}
	}

	if (((_mcr & MCR_RTS) != 0) && ((RECEIVE_SIZE - (_receive_head - _receive_tail)) < RECEIVE_ROOM)) {
		_mcr &= (uint8_t)~MCR_RTS;
		_out(UART_MCR, _mcr);
	}
}

static void
_fill(void)
{
	if (((_in(UART_LSR) & LSR_THRE) != 0) && ((_msr & MSR_CTS) != 0)) {
		for (uint32_t i = 0; (i < FIFO_SIZE) && (_send_tail != _send_head); i++) {
			_out(UART_RBR_THR_DLL, _send[_send_tail & SEND_MASK]);
			_send_tail++;
		}
	}

	// On only while there is something to send and the modem takes it: CTS's change is a modem status interrupt.
	const uint8_t ier = ((_send_tail != _send_head) && ((_msr & MSR_CTS) != 0)) ? (_ier | IER_SEND)
	    : (uint8_t)(_ier & ~IER_SEND);

	if (ier != _ier) {
		_ier = ier;
		_out(UART_IER_DLM, _ier);
	}
}

// Everything the UART asks for, until it asks no more: its interrupt line must fall for the next one to be seen. Not to be
// interrupted by itself.
static void
_service(void)
{
	for (uint32_t i = 0; i < SERVICE_PASSES; i++) {
		_msr = _in(UART_MSR);
		_drain();
		_fill();

		if ((_in(UART_IIR_FCR) & IIR_NONE) != 0) {
			break;
		}
	}
}

static void
_interrupt_handler_netlink(void)
{
	_service();
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
}

static void
_service_masked(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_service();
	cpu_intc_mask_set(mask);
}

static void
_mcr_set(uint8_t set, uint8_t clear)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_mcr = (uint8_t)((_mcr | set) & ~clear);
	_out(UART_MCR, _mcr);
	cpu_intc_mask_set(mask);
}

static uint32_t
_queue(const uint8_t *bytes, uint32_t size)
{
	const uint32_t head = _send_head;
	const uint32_t room = SEND_SIZE - (head - _send_tail);
	const uint32_t count = (size < room) ? size : room;

	for (uint32_t i = 0; i < count; i++) {
		_send[(head + i) & SEND_MASK] = bytes[i];
	}
	__asm__ volatile ("" : : : "memory");
	_send_head = head + count;
	_service_masked();

	return count;
}

static bool
_take(uint8_t *byte)
{
	const uint32_t tail = _receive_tail;

	if (tail == _receive_head) {
		return false;
	}
	*byte = _receive[tail & RECEIVE_MASK];
	_receive_tail = tail + 1;

	return true;
}

static void
_receive_forget(void)
{
	_receive_tail = _receive_head;
	_line_size = 0;
}

static void
_step_set(step_t step, uint32_t limit_ms)
{
	_step = step;
	_since_ms = __net_ms_get();
	_limit_ms = limit_ms;
}

static void
_command(const char *text, step_t step, uint32_t limit_ms)
{
	_line_size = 0;
	(void)_queue((const uint8_t *)text, strlen(text));
	_step_set(step, limit_ms);
}

static void
_ready(net_modem_result_t result)
{
	_result = result;
	_state = NET_MODEM_READY;
	_step = STEP_IDLE;
}

static void
_reset_send(void)
{
	_command("ATZ\r", STEP_RESET, COMMAND_MS);
}

// A result code's line, verbose (ATV1).
static void
_result_line(const char *text)
{
	const bool ok = (strcmp(text, "OK") == 0);

	switch (_step) {
	case STEP_RESET:
		// No echo, results in words, the codes of X4, CONNECT with the line's rate (W2), DCD as the carrier (&C1),
		// DTR's fall hangs up (&D2), RTS/CTS (&K3).
		if (ok) {
			_command("ATE0V1Q0X4W2&C1&D2&K3\r", STEP_SETTINGS, COMMAND_MS);
		}
		break;
	case STEP_SETTINGS:
		if (ok) {
			_ready(NET_MODEM_OK);
		}
		break;
	case STEP_DIAL:
	case STEP_ABORT:
		if (strncmp(text, "CONNECT", 7) == 0) {
			_rate = (uint32_t)strtoul(&text[7], NULL, 10);
			_state = NET_MODEM_CONNECTED;
			_result = NET_MODEM_OK;
			_step = STEP_IDLE;
			_data = true;
		} else if (strcmp(text, "NO CARRIER") == 0) {
			_ready((_step == STEP_ABORT) ? _result : NET_MODEM_NO_CARRIER);
		} else if (strcmp(text, "BUSY") == 0) {
			_ready(NET_MODEM_BUSY);
		} else if (strcmp(text, "NO DIALTONE") == 0) {
			_ready(NET_MODEM_NO_DIALTONE);
		} else if (strcmp(text, "NO ANSWER") == 0) {
			_ready(NET_MODEM_NO_ANSWER);
		} else if (strcmp(text, "ERROR") == 0) {
			_ready(NET_MODEM_ERROR);
		}
		break;
	case STEP_GUARD_AFTER:
		if (ok) {
			_command("ATH0\r", STEP_ATH, COMMAND_MS);
		}
		break;
	case STEP_ATH:
		if (ok) {
			_ready(NET_MODEM_OK);
		}
		break;
	default:
		break;
	}
}

// The modem's answer to a command. With none awaited nothing is taken: the bytes are the program's read()'s, those after
// CONNECT's line and those left of a call that fell.
static void
_lines(void)
{
	uint8_t byte;

	while ((_step != STEP_IDLE) && (_step != STEP_DTR) && _take(&byte)) {
		if (byte == '\n') {
			_line[_line_size] = '\0';
			_line_size = 0;
			_result_line(_line);
		} else if ((byte != '\r') && (_line_size < (LINE_SIZE - 1))) {
			_line[_line_size++] = (char)byte;
		}
	}
}

static void
_turn(void)
{
	_service_masked();

	if (((_mcr & MCR_RTS) == 0) && ((_receive_head - _receive_tail) < (RECEIVE_SIZE / 2))) {
		_mcr_set(MCR_RTS, 0);
	}

	_lines();

	const uint32_t waited = __net_ms_get() - _since_ms;
	const bool carrier = ((_msr & MSR_CARRIER) != 0);

	if ((_state == NET_MODEM_CONNECTED) && !carrier) {
		_ready(NET_MODEM_NO_CARRIER);
		return;
	}

	switch (_step) {
	case STEP_RESET:
	case STEP_SETTINGS:
		if (waited >= _limit_ms) {
			if (++_tries < INIT_TRIES) {
				_reset_send();
			} else {
				_result = NET_MODEM_SILENT;
				_state = NET_MODEM_CLOSED;
				_step = STEP_IDLE;
			}
		}
		break;
	case STEP_DIAL:
		if (waited >= _limit_ms) {
			// Any character aborts a dial.
			_result = NET_MODEM_NO_ANSWER;
			_command("\r", STEP_ABORT, COMMAND_MS);
		}
		break;
	case STEP_ABORT:
		if (waited >= _limit_ms) {
			_ready(_result);
		}
		break;
	case STEP_DTR:
		if (!carrier && (waited >= DTR_MS)) {
			_mcr_set(MCR_DTR, 0);
			_receive_forget();
			_ready(NET_MODEM_OK);
		} else if (waited >= HANGUP_MS) {
			// DTR didn't hang it up: back to commands with +++ and then ATH0.
			_mcr_set(MCR_DTR, 0);
			_step_set(STEP_GUARD_BEFORE, GUARD_MS);
		}
		break;
	case STEP_GUARD_BEFORE:
		if (waited >= _limit_ms) {
			_receive_forget();
			_command("+++", STEP_GUARD_AFTER, GUARD_MS + COMMAND_MS);
		}
		break;
	case STEP_GUARD_AFTER:
	case STEP_ATH:
		if (waited >= _limit_ms) {
			_ready(carrier ? NET_MODEM_ERROR : NET_MODEM_OK);
		}
		break;
	default:
		break;
	}
}

static uint32_t
_read(void *work __unused, uint8_t *bytes, uint32_t size)
{
	uint32_t count = 0;

	// In a call, or what is left of one.
	if (!_open || !_data || (_state == NET_MODEM_CALLING) || (_state == NET_MODEM_HANGING_UP)) {
		return 0;
	}
	while ((count < size) && _take(&bytes[count])) {
		count++;
	}

	return count;
}

static uint32_t
_write(void *work __unused, const uint8_t *bytes, uint32_t size)
{
	// With no call the bytes are for nobody, and in command mode they would be taken as commands.
	if (!_open || (_state != NET_MODEM_CONNECTED)) {
		return size;
	}

	return _queue(bytes, size);
}

static bool
_gone(void *work __unused)
{
	return (_data && (_state != NET_MODEM_CONNECTED) && (_receive_head == _receive_tail));
}

// Whether there is a modem: it keeps what its scratch register is given.
static bool
_probe(void)
{
	const uint32_t start = __net_ms_get();

	do {
		_out(UART_SCR, 0x5A);

		const bool first = (_in(UART_SCR) == 0x5A);

		_out(UART_SCR, 0xA5);
		if (first && (_in(UART_SCR) == 0xA5)) {
			return true;
		}
	} while ((__net_ms_get() - start) < PROBE_MS);

	return false;
}

const net_serial_t *
net_modem_open(const net_modem_config_t *config)
{
	static const net_modem_config_t defaults = {0};
	static const net_serial_t serial = {.read = _read, .write = _write, .gone = _gone, .work = NULL};

	if (config == NULL) {
		config = &defaults;
	}

	const uint32_t rate = (config->rate == 0) ? NET_MODEM_RATE_DEFAULT : config->rate;

	if ((cpu_dual_executor_get() != CPU_MASTER) || (rate > UART_CLOCK_RATE)) {
		return NULL;
	}

	const uint32_t divisor = UART_CLOCK_RATE / rate;

	if (divisor > 0xFFFF) {
		return NULL;
	}

	net_modem_close();
	__net_start();

	// Off first: a call that a program before this one left is dropped, and the UART starts from its reset.
	(void)smpc_smc_call((cpu_smpc_cmd_t)SMPC_NETLINK_OFF);
	(void)smpc_smc_call((cpu_smpc_cmd_t)SMPC_NETLINK_ON);

	_result = NET_MODEM_OK;
	if (!_probe()) {
		(void)smpc_smc_call((cpu_smpc_cmd_t)SMPC_NETLINK_OFF);
		_result = NET_MODEM_NONE;
		return NULL;
	}

	_receive_head = 0;
	_receive_tail = 0;
	_send_head = 0;
	_send_tail = 0;
	_line_size = 0;
	_rate = 0;
	_data = false;
	_tries = 0;
	(void)memset(&_counts, 0, sizeof(_counts));

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	_out(UART_IER_DLM, 0);
	_out(UART_LCR, LCR_DIVISOR);
	_out(UART_RBR_THR_DLL, (uint8_t)divisor);
	_out(UART_IER_DLM, (uint8_t)(divisor >> 8));
	_out(UART_LCR, LCR_8N1);
	_out(UART_IIR_FCR, FCR_VALUE);
	_mcr = MCR_DTR | MCR_RTS | MCR_OUT2;
	_out(UART_MCR, _mcr);
	_msr = _in(UART_MSR);

	_ihr_before = scu_ic_ihr_get(SCU_IC_INTERRUPT_EXTERNAL_12);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_EXTERNAL_12, _interrupt_handler_netlink);
	_ims_before = ((scu_ic_mask_get() & SCU_IC_MASK_A_BUS) != 0);
	MEMORY_WRITE(32, SCU(AIACK), AIACK_VALID);
	scu_ic_mask_chg((scu_ic_mask_t)~SCU_IC_MASK_A_BUS, SCU_IC_MASK_NONE);

	_ier = IER_RECEIVE | IER_LINE | IER_MODEM;
	_out(UART_IER_DLM, _ier);

	_open = true;
	cpu_intc_mask_set(mask);

	_state = NET_MODEM_STARTING;
	__net_modem_turn = _turn;
	_reset_send();

	return &serial;
}

void
net_modem_close(void)
{
	if (!_open || (cpu_dual_executor_get() != CPU_MASTER)) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_open = false;
	_out(UART_IER_DLM, 0);
	_out(UART_MCR, 0);
	if (_ims_before != 0) {
		scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_A_BUS);
	}
	scu_ic_ihr_set(SCU_IC_INTERRUPT_EXTERNAL_12, _ihr_before);
	cpu_intc_mask_set(mask);

	(void)smpc_smc_call((cpu_smpc_cmd_t)SMPC_NETLINK_OFF);

	_state = NET_MODEM_CLOSED;
	_step = STEP_IDLE;
	_data = false;
	__net_modem_turn = NULL;
}

static bool
_call(const char *command)
{
	if (!_open || (_state != NET_MODEM_READY)) {
		return false;
	}

	_data = false;
	_rate = 0;
	_receive_forget();
	_state = NET_MODEM_CALLING;
	_result = NET_MODEM_OK;
	_command(command, STEP_DIAL, DIAL_MS);

	return true;
}

bool
net_modem_dial(const char *number)
{
	// The digits and the marks a dial string takes.
	static const char marks[] = "0123456789*#,-() PTW!@;ABCD";
	char command[NUMBER_SIZE_MAX + 8] = "ATDT";

	if ((number == NULL) || (number[0] == '\0') || (strlen(number) > NUMBER_SIZE_MAX) ||
	    (strspn(number, marks) != strlen(number))) {
		return false;
	}
	(void)strcat(command, number);
	(void)strcat(command, "\r");

	return _call(command);
}

bool
net_modem_answer(void)
{
	return _call("ATA\r");
}

void
net_modem_hangup(void)
{
	if (!_open) {
		return;
	}

	if (_state == NET_MODEM_CALLING) {
		if (_step == STEP_DIAL) {
			_result = NET_MODEM_OK;
			_command("\r", STEP_ABORT, COMMAND_MS);
		}
		return;
	}
	if (_state != NET_MODEM_CONNECTED) {
		return;
	}

	_data = false;
	_state = NET_MODEM_HANGING_UP;
	_send_tail = _send_head;
	_mcr_set(0, MCR_DTR);
	_step_set(STEP_DTR, DTR_MS);
}

net_modem_state_t
net_modem_state_get(void)
{
	return _state;
}

net_modem_result_t
net_modem_result_get(void)
{
	return _result;
}

uint32_t
net_modem_rate_get(void)
{
	return (_state == NET_MODEM_CONNECTED) ? _rate : 0;
}

void
net_modem_counts_get(net_modem_counts_t *counts)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	*counts = _counts;
	cpu_intc_mask_set(mask);
}
