/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _CPU_INTERNAL_H_
#define _CPU_INTERNAL_H_

#include <stdbool.h>

#include <scu-internal.h>

#include <cpu/map.h>
#include <cpu/registers.h>

extern void __cpu_init(void);
extern void __cpu_divu_init(void);
extern void __cpu_dual_restart(void);
extern void __cpu_dmac_init(void);
extern void __cpu_sci_init(void);
extern void __cpu_sci_stdio_init(void);

/* What the SDK sends through the SCI of the CPU that calls (cpu_sci_tx.c, #26). These are the only ones that write
 * its TDR: anything else would put its characters inside a line */

/* A line, its newline included, into the CPU's FIFO, which TXI sends: it never waits, and a line that doesn't fit is
 * discarded and counted, and an error line with how many goes out before any newer line. From any interrupt level */
extern void __cpu_sci_tx_line_put(const char *line, uint32_t length);
/* One character of stdout or stderr (stdio.c), never lost: it waits for the FIFO's characters before it, and for TDR */
extern void __cpu_sci_tx_char_put(char ch);
/* TXI's handler (cpu_sci.c) calls it first: true when the interrupt was the FIFO's, and it is done. Weak there, so a
 * program with nothing that sends links none of cpu_sci_tx.c */
extern bool __cpu_sci_tx_interrupt(void);
/* Sends what the FIFO holds by polling, at whatever interrupt level, and waits until the last character has left.
 * It gives up on an SCI whose clock doesn't run. For a CPU about to stop: _exit and abort name it as weak, so a
 * program with nothing in it to fill a FIFO links none */
extern void __cpu_sci_tx_flush(void);
/* A crash's text, an assert's or an exception's (#25): call it as the crash starts, before anything else it does,
 * the screen included, since it needs nothing but this CPU and its SCI. It masks every interrupt and leaves them
 * masked, sends the lines still in the FIFO (the overflow line too) and then the text, by polling, and returns once
 * the last character has left. It may be called again for more text, and it gives up on an SCI whose clock doesn't
 * run, so the caller always goes on to the screen */
extern void __cpu_sci_tx_crash_puts(const char *text);

/* The user break controller of the CPU that calls it: its stack guard on channel A (cpu_ubc.c, #194) */
extern void __cpu_ubc_init(void);

/* An exception of the CPU that calls it: its crash, which doesn't return (cpu_init.c). `at` is what its saved PC
 * says, a CRASH_AT_* (crash/crash-asm.h) */
extern void __exception_assert(const cpu_registers_t * restrict regs, const char * restrict exception_name,
  uint32_t at) __noreturn;

#endif /* !_CPU_INTERNAL_H_ */
