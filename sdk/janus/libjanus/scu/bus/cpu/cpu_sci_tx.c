/**
 *    Name:         cpu_sci_tx.c
 *    Description:  What the SDK sends through each CPU's SCI (#26, #48): the only code that writes its TDR for
 *                  stdout and stderr, the log's lines, dbgio's SCI device and a crash's text
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *                  09-12-2026 (#583: the master's VCRB by its claim, as the start's description leaves it)
 *                  27-12-2026 (#1076: the master's SCI taken by the PC link; #1080: its text kept for the PC meanwhile)
 *                  28-12-2026 (#1117: stdout's wait has a limit too, and an SCI that ran past it isn't waited for again)
 *    Author:       Sebastian Toyos
 *
 *    Each CPU has its own SCI and its own FIFO here, and only that CPU touches them, so the two need no lock
 *    between them and the cache can't come in between. Within a CPU, what changes a FIFO or writes TDR runs at
 *    interrupt level 15.
 *
 *    A line (__cpu_sci_tx_line_put) never waits for the wire: it goes into the FIFO whole and the
 *    transmit-data-empty interrupt (TXI) sends it a character at a time, or it doesn't fit and it is discarded
 *    and counted. A character of stdout (__cpu_sci_tx_char_put) and a crash's text (__cpu_sci_tx_crash_puts) do
 *    wait, by polling: they are what must not be lost. Not for ever: an SCI that doesn't free TDR in the time of two
 *    characters isn't sending (_ssr_wait), and what is written to it then is lost and waits no more. What says
 *    whose character is next is one function, _fifo_next_send, which everything here asks before it writes TDR: the
 *    FIFO goes first. So the characters
 *    go out in the order they were written, and no other text lands inside a line of the FIFO. It would whenever
 *    stdout is written at TXI's level or above, in a handler or with interrupts masked, where TXI can't take TDR
 *    first (docs/decisions.md says why stdout doesn't go into the FIFO too).
 *
 *    While the PC link has the master's SCI (__cpu_sci_tx_take), nothing here writes TDR: the lines and stdout's characters
 *    stay in the FIFO, in a buffer the program may give for it, and the PC asks for them (__cpu_sci_tx_taken_start).
 *
 *    Where the pages and sections below are from: the SH7604 hardware manual.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/sci.h>

#include "cpu-internal.h"

// SCR (13.2.6, pp. 339-341).
#define SCR_TIE			0x80	// the transmit-data-empty interrupt (TXI)
#define SCR_TE			0x20	// the transmitter
// SSR (13.2.7, pp. 342-345).
#define SSR_TDRE		0x80	// TDR is free for the next character
#define SSR_TEND		0x04	// the transmission ended
// SMR (13.2.5, pp. 336-338).
#define SMR_CKS			0x03	// n, the clock's divisor

// VCRB: TXI's vector in bits 14-8 and TEI's in bits 6-0 (5.3.5, pp. 92-93).
#define VCRB_TXI_SHIFT		8

#define MASK_ALL		15	// SR's I3-I0 at 15: no interrupt but the NMI and the user break

// TXI's level (IPRB, 5.3.2, p. 90). On the master the lowest one, so that every other interrupt goes before the
// log's. TDR holds a character while TSR sends the one before, so TXI may wait a whole character (a millisecond at
// 9600 bit/s) and the line has no gap. The slave runs with the level at 14 (_slave_init, cpu_dual.c), so only 15
// gets through, and in the ICI mode, where the entry itself is a handler at 15, TXI waits for it to return.
#define TXI_PRIORITY_MASTER	1
#define TXI_PRIORITY_SLAVE	15

// Each FIFO's bytes, a power of two. At 9600 bit/s, 1024 are 1.07 seconds of line, which is also how long a crash
// may take to send what the FIFO holds, before its own text and the screen's. A line takes its length, so some 20
// or 30 fit.
#define FIFO_SIZE		1024
#define FIFO_MASK		(FIFO_SIZE - 1)

// What the FIFO sends in place of the lines it discarded, with how many they were. It is an error line, as the log's
// error lines are (kernel/sys/log.c).
#define OVERFLOW_PREFIX		"error: log overflow, lines lost: "
#define OVERFLOW_SUFFIX		"\n"
#define UINT32_DIGITS		10	// 4294967295
// A newline ahead of it too, after a text of dbgio's that had none.
#define OVERFLOW_SIZE		(1 + sizeof(OVERFLOW_PREFIX) - 1 + UINT32_DIGITS + sizeof(OVERFLOW_SUFFIX) - 1)

// The longest wait for a flag of SSR, in characters: the one in TSR, and the one in TDR after it. A character is
// 12 bits at most (start, 8 data, parity, 2 stop bits: table 13.11, p. 355) and a bit 128 x 4^n x (N + 1) cycles
// in asynchronous mode (13.2.8, p. 349), where a bit in synchronous mode is 8 times shorter.
#define WAIT_CHARS		2
#define CHAR_BITS		12
#define BIT_CYCLES(n, brr)	((128UL << (2 * (n))) * ((brr) + 1UL))

// The counts are volatile because TXI's handler changes them too, and __cpu_sci_tx_flush reads them between its
// sections, with interrupts on. Setting the interrupt level is a compiler barrier (cpu_reg_sr_set, #358), which
// keeps the sections' own accesses in them.
typedef struct fifo {
	// The bytes that went in and came out since the start, so head - tail are the ones in it. The next byte goes
	// into head % FIFO_SIZE, and the next one out is at tail % FIFO_SIZE.
	volatile uint32_t head;
	volatile uint32_t tail;
	// The lines discarded and not reported yet. While it isn't 0 nothing is put in without the overflow line
	// ahead of it.
	volatile uint32_t lost;
	// Its bytes, a power of two of them, and that less one.
	char *data;
	uint32_t mask;
	// This CPU's SCI didn't set a flag in the longest time a working one takes, and TDRE hasn't been seen at 1 since: no
	// wait is made for it (#1117). Each one is 18 ms at 9600 bit/s (measured on the native), so a printf of 55 characters
	// would take a second.
	volatile bool stopped;
} fifo_t;

static char _data[2][FIFO_SIZE];

// By cpu_which_t.
static fifo_t _fifos[2] = {
	{ .data = _data[0], .mask = FIFO_MASK },
	{ .data = _data[1], .mask = FIFO_MASK }
};

// The master's SCI is the PC link's (kernel/link/pc_link.c, #1076): a character written here would land in the middle of
// an answer. Only the master reads and writes these two.
static bool _taken;
// A character of stdout didn't fit: the rest of its line doesn't go in either, so the line counts once.
static bool _taken_dropping;

static fifo_t *
_fifo_get(void)
{
	return &_fifos[cpu_dual_executor_get()];
}

static bool
_taken_get(void)
{
	return (_taken && (cpu_dual_executor_get() == CPU_MASTER));
}

static bool
_fifo_empty(const fifo_t *fifo)
{
	return ((fifo->head == fifo->tail) && (fifo->lost == 0));
}

// The bytes first and the head last: an exception in the middle leaves a FIFO a crash can still send.
static void
_fifo_append(fifo_t *fifo, const char *text, uint32_t length)
{
	const uint32_t start = fifo->head & fifo->mask;
	const uint32_t until_end = (fifo->mask + 1) - start;
	const uint32_t first = (length < until_end) ? length : until_end;

	(void)memcpy(&fifo->data[start], text, first);
	(void)memcpy(&fifo->data[0], &text[first], length - first);

	// The bytes aren't volatile: they are in memory before the head says so.
	__asm__ volatile ("" : : : "memory");

	fifo->head = fifo->head + length;
}

// The overflow line for the FIFO's lost lines into `line`, OVERFLOW_SIZE bytes with no end. Its length. Written by
// hand and not with snprintf: the TXI handler calls it.
static uint32_t
_overflow_line(const fifo_t *fifo, char *line)
{
	char digits[UINT32_DIGITS];
	uint32_t count = 0;
	uint32_t lost = fifo->lost;

	do {
		digits[count++] = (char)('0' + (lost % 10));
		lost /= 10;
	} while (lost != 0);

	uint32_t length = 0;

	// What went in last is still in the array, sent or not.
	if ((fifo->head != 0) && (fifo->data[(fifo->head - 1) & fifo->mask] != '\n')) {
		line[length++] = '\n';
	}

	(void)memcpy(&line[length], OVERFLOW_PREFIX, sizeof(OVERFLOW_PREFIX) - 1);
	length += sizeof(OVERFLOW_PREFIX) - 1;

	while (count > 0) {
		line[length++] = digits[--count];
	}

	(void)memcpy(&line[length], OVERFLOW_SUFFIX, sizeof(OVERFLOW_SUFFIX) - 1);

	return (length + sizeof(OVERFLOW_SUFFIX) - 1);
}

// Figure 13.5's write (p. 358), with TDRE read at 1 just before, at level 15: the character into TDR, then TDRE
// cleared (SSR read with it at 1 and written back with it at 0).
static void
_tdr_write(char ch)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_ioregs->tdr = (uint8_t)ch;
	cpu_ioregs->ssr = cpu_ioregs->ssr & ~SSR_TDRE;
}

// Sends this CPU's FIFO's next character, at level 15 and with TDRE at 1. False when the FIFO has nothing to send,
// and then TDR is the caller's. TXI is on exactly while the FIFO has characters: with nothing to send it would ask
// again and again, as TDRE stays at 1.
//
// The overflow line goes in here when the FIFO is empty, for the lines discarded with no line after them that could
// bring it in. Nothing newer is in front of it: while there are lost lines no line goes in without it.
static bool
_fifo_next_send(fifo_t *fifo)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	const bool sending = !_fifo_empty(fifo);

	// TDRE is at 1: the SCI sends, or sends again.
	fifo->stopped = false;

	if (sending) {
		if (fifo->head == fifo->tail) {
			char line[OVERFLOW_SIZE];
			const uint32_t length = _overflow_line(fifo, line);

			_fifo_append(fifo, line, length);
			fifo->lost = 0;
		}

		_tdr_write(fifo->data[fifo->tail & fifo->mask]);
		fifo->tail = fifo->tail + 1;
	}

	if (_fifo_empty(fifo)) {
		cpu_ioregs->scr = cpu_ioregs->scr & ~SCR_TIE;
	}

	// "A read instruction for synchronization" between a source's clear and the RTE, or the LDC that lowers the
	// level (5.7, note 3, on-chip sources, p. 105): TDRE's and TIE's clears have reached the SCI after it.
	(void)cpu_ioregs->ssr;

	return sending;
}

// What cpu_sci.c's TXI handler calls first. True when the interrupt was the FIFO's, which has cleared TDRE or TIE, so
// the source is cleared before the RTE. TDRE is read again because the request may be older than what cleared it:
// stdout's wait, for one. __used: cpu_sci.c names it as weak.
bool __used
__cpu_sci_tx_interrupt(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	fifo_t * const fifo = _fifo_get();

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	const bool sending = !_fifo_empty(fifo);

	if (sending && ((cpu_ioregs->ssr & SSR_TDRE) != 0)) {
		(void)_fifo_next_send(fifo);
	}

	cpu_intc_mask_set(mask);

	return sending;
}

// Starts the FIFO's sending if it isn't already, at level 15. TIE goes on before the first character: whether the
// SCI asks while TDRE is 1 or only when the transfer to TSR sets it (13.4, p. 380, and 13.3.2, step 2, p. 359, say
// one each), the first character's own transfer then asks for the second.
//
// The level and the vector, registers of each CPU's own, are set at each start and not once: an SSHON starts the
// slave again with them reset, and __cpu_sci_init sets only the master's. The handler is cpu_sci.c's, which the
// master sets in the slave's table at its start (set from the slave, the BIOS's call left the slave's entry as it
// was, sdk/tests/log) and in its own here, at the first start (#504). While the FIFO has characters TXI is the FIFO's and TIE is cleared after the last one, so a
// program that uses TXI itself can't log on the same CPU.
static void
_fifo_start(fifo_t *fifo)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if ((cpu_ioregs->scr & SCR_TIE) != 0) {
		return;
	}

	cpu_sci_interrupt_priority_set((cpu_dual_executor_get() == CPU_MASTER)
	    ? TXI_PRIORITY_MASTER : TXI_PRIORITY_SLAVE);

	// The slave's VCRB whole; the master's TXI field and vector when it claims them, which writes only what differs:
	// with SYS_START_INTC_BIOS its VCRB is the BIOS's but for TXI (#583), and Janus's start leaves the BIOS's vector
	// there until a service asks for it (#504).
	if (cpu_dual_executor_get() != CPU_MASTER) {
		cpu_ioregs->vcrb = (CPU_INTC_INTERRUPT_SCI_TXI << VCRB_TXI_SHIFT) | CPU_INTC_INTERRUPT_SCI_TEI;
	}
	__cpu_sci_txi_claim();

	cpu_ioregs->scr = cpu_ioregs->scr | SCR_TIE;

	if ((cpu_ioregs->ssr & SSR_TDRE) != 0) {
		(void)_fifo_next_send(fifo);
	}
}

// Waits by polling for a flag of SSR, for as long as a working SCI can take to set it. False when it didn't: a
// program left the SCI on an external clock (CKE1, 13.2.6, p. 341) with nothing driving SCK, or an emulator has no
// SCI (its registers read 0 in Mednafen 1.29, #1117). The program must go on then, and a crash's text
// still reach the screen. A pass of the loop takes at least a cycle, so the wait is never cut short.
//
// The time counts from the FIFO's last character: with interrupts on, TXI takes TDR as soon as it is free, so the loop
// may not see TDRE at 1 once until the FIFO is empty, a second with it full. An SCI that takes the FIFO's sends.
//
// After one that ran out the next ones don't wait: they only look. TDRE at 1 is what says that the SCI sends again;
// TEND isn't, as an SCI that takes no character may leave it as it was.
static bool
_ssr_wait(uint8_t flag)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	fifo_t * const fifo = _fifo_get();

	const uint32_t passes_most = WAIT_CHARS * CHAR_BITS * BIT_CYCLES(cpu_ioregs->smr & SMR_CKS, cpu_ioregs->brr);

	uint32_t passes = fifo->stopped ? 0 : passes_most;
	uint32_t tail = fifo->tail;

	while ((cpu_ioregs->ssr & flag) == 0) {
		if (fifo->tail != tail) {
			tail = fifo->tail;
			passes = passes_most;
		}

		if (passes == 0) {
			fifo->stopped = true;
			return false;
		}

		passes--;
	}

	if (flag == SSR_TDRE) {
		fifo->stopped = false;
	}

	return true;
}

// A text whole into the FIFO, with the overflow line ahead of it when lines were lost before it; or it is lost too, and
// false. At level 15.
static bool
_fifo_put(fifo_t *fifo, const char *text, uint32_t length)
{
	const uint32_t room = (fifo->mask + 1) - (fifo->head - fifo->tail);
	const uint32_t overflow_most = (fifo->lost == 0) ? 0 : OVERFLOW_SIZE;

	// Two comparisons, so that no length wraps the sum. The overflow line's longest and not its own length: it is written
	// only when it goes in, as this is at level 15, where the PC link's receiver waits (a full FIFO's lines took over 2000
	// cycles each with the slave on the bus, and a character comes every 5120 at 52488 bit/s).
	if ((length > room) || (overflow_most > (room - length))) {
		fifo->lost = fifo->lost + 1;
		return false;
	}

	if (overflow_most > 0) {
		char overflow[OVERFLOW_SIZE];
		const uint32_t overflow_length = _overflow_line(fifo, overflow);

		_fifo_append(fifo, overflow, overflow_length);
		fifo->lost = 0;
	}

	_fifo_append(fifo, text, length);

	return true;
}

void
__cpu_sci_tx_line_put(const char *line, uint32_t length)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if (length == 0) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	// With TE at 0, the program silenced its SCI, as stdout's characters are: there is no line to fill the FIFO
	// for, and no transfer to TSR to ask for TXI.
	if ((cpu_ioregs->scr & SCR_TE) != 0) {
		fifo_t * const fifo = _fifo_get();

		(void)_fifo_put(fifo, line, length);

		// Also when the line was lost: one longer than the FIFO leaves nothing in it but the count.
		if (!_taken_get()) {
			_fifo_start(fifo);
		}
	}

	cpu_intc_mask_set(mask);
}

// stdout's character with the SCI taken: into the FIFO, which the PC empties. It can't wait for the wire here, so past the
// FIFO's end a line is cut, and counted as one lost.
static void
_taken_char_put(char ch)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	if (!_taken_dropping) {
		_taken_dropping = !_fifo_put(_fifo_get(), &ch, 1);
	}
	if (ch == '\n') {
		_taken_dropping = false;
	}

	cpu_intc_mask_set(mask);
}

// __used, as the flush below: a program's printf is a builtin, so stdio.c, which calls this, can be linked after LTO
// has dropped it. cpu_ubc.c's fprintf kept it in every program until its text went to the crash's (#25).
void __used
__cpu_sci_tx_char_put(char ch)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if (_taken_get()) {
		_taken_char_put(ch);
		return;
	}

	while (true) {
		// TDRE is waited for at the caller's level (a character is about a millisecond) and read again at level
		// 15, as an interrupt may write TDR in between (#48). An SCI that isn't sending loses the character: waiting for
		// it with no limit stopped the program at its first printf in an emulator without one (#1117).
		if (!_ssr_wait(SSR_TDRE)) {
			return;
		}

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(MASK_ALL);

		bool sent = false;

		if (((cpu_ioregs->ssr & SSR_TDRE) != 0) && !_fifo_next_send(_fifo_get())) {
			_tdr_write(ch);
			sent = true;
		}

		cpu_intc_mask_set(mask);

		if (sent) {
			return;
		}
	}
}

// __used: GCC takes abort and _exit for builtins, so a call to one can show up only in LTO's output, and their
// objects, linked after it, ask for this once LTO has dropped it ("undefined reference to `___cpu_sci_tx_flush'",
// sdk/tests/log). stdio.c says the same of stdout (#48).
void __used
__cpu_sci_tx_flush(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	fifo_t * const fifo = _fifo_get();

	if (_taken_get()) {
		return;
	}

	while (!_fifo_empty(fifo)) {
		if (!_ssr_wait(SSR_TDRE)) {
			return;
		}

		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(MASK_ALL);

		if ((cpu_ioregs->ssr & SSR_TDRE) != 0) {
			(void)_fifo_next_send(fifo);
		}

		cpu_intc_mask_set(mask);
	}

	(void)_ssr_wait(SSR_TEND);
}

// __used as the flush above, for _exit.
void __used
__cpu_sci_tx_last(void)
{
	// Nobody answers the PC any more, so what it hasn't asked for goes out as text. No more than this file's own FIFO holds:
	// the time a crash may take.
	if (_taken_get()) {
		fifo_t * const fifo = _fifo_get();

		if ((fifo->head - fifo->tail) > FIFO_SIZE) {
			fifo->tail = fifo->head - FIFO_SIZE;
		}
		_taken = false;
	}

	__cpu_sci_tx_flush();
}

// The FIFO in another buffer, with what it holds: the newest whole lines, when not all of it fits. At level 15.
static void
_fifo_move(fifo_t *fifo, char *data, uint32_t size)
{
	const uint32_t head = fifo->head;

	uint32_t tail = fifo->tail;

	while ((head - tail) > size) {
		// The oldest line.
		while ((tail != head) && (fifo->data[tail & fifo->mask] != '\n')) {
			tail++;
		}
		if (tail != head) {
			tail++;
		}
		fifo->lost = fifo->lost + 1;
	}

	const uint32_t count = head - tail;

	for (uint32_t i = 0; i < count; i++) {
		data[i] = fifo->data[(tail + i) & fifo->mask];
	}

	fifo->data = data;
	fifo->mask = size - 1;
	fifo->tail = 0;
	fifo->head = count;
}

void
__cpu_sci_tx_take(char *data, uint32_t size)
{
	fifo_t * const fifo = &_fifos[CPU_MASTER];

	__cpu_sci_tx_flush();

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	uint32_t power = FIFO_SIZE;

	while ((power <= (UINT32_MAX / 2)) && ((power * 2) <= size)) {
		power *= 2;
	}

	// A line of a handler's since the flush goes with it.
	((volatile cpu_ioregs_t *)CPU_IOREG_BASE)->scr &= (uint8_t)~SCR_TIE;
	if (size >= FIFO_SIZE) {
		_fifo_move(fifo, data, power);
	}

	_taken = true;
	_taken_dropping = false;

	cpu_intc_mask_set(mask);
}

void
__cpu_sci_tx_give(void)
{
	fifo_t * const fifo = &_fifos[CPU_MASTER];

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	if (fifo->data != _data[CPU_MASTER]) {
		_fifo_move(fifo, _data[CPU_MASTER], FIFO_SIZE);
	}

	_taken = false;

	// What the PC didn't ask for goes out as the log always does.
	if (!_fifo_empty(fifo)) {
		_fifo_start(fifo);
	}

	cpu_intc_mask_set(mask);
}

uint32_t
__cpu_sci_tx_taken_start(uint32_t position, uint32_t room, uint32_t *first)
{
	fifo_t * const fifo = &_fifos[CPU_MASTER];

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	// Up to there the PC has it. A position that isn't in the FIFO is a PC that has just come.
	if ((position - fifo->tail) <= (fifo->head - fifo->tail)) {
		fifo->tail = position;
	}

	if (fifo->lost != 0) {
		char line[OVERFLOW_SIZE];
		const uint32_t length = _overflow_line(fifo, line);

		if (length <= ((fifo->mask + 1) - (fifo->head - fifo->tail))) {
			_fifo_append(fifo, line, length);
			fifo->lost = 0;
		}
	}

	const uint32_t count = fifo->head - fifo->tail;

	*first = fifo->tail;

	cpu_intc_mask_set(mask);

	return (count < room) ? count : room;
}

uint8_t
__cpu_sci_tx_taken_byte(uint32_t position)
{
	const fifo_t * const fifo = &_fifos[CPU_MASTER];

	return (uint8_t)fifo->data[position & fifo->mask];
}

void
__cpu_sci_tx_crash_puts(const char *text)
{
	// Not restored: after a crash nothing else is to run.
	cpu_intc_mask_set(MASK_ALL);

	__cpu_sci_tx_last();

	for (const char *c = text; *c != '\0'; c++) {
		if (!_ssr_wait(SSR_TDRE)) {
			return;
		}

		_tdr_write(*c);
	}

	(void)_ssr_wait(SSR_TEND);
}
