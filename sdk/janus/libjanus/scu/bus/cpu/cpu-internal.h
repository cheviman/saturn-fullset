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

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/registers.h>

/* A vector of the master's on-chip modules (SCI, FRT, WDT, DMAC, DIVU: 0x60-0x66, 0x68, 0x6C-0x6E, the numbers
 * Janus gives their VCRs) is Janus's from the call that asks for its service on, not from Janus's start: so a program
 * that asks for none of them keeps the BIOS's there, as SGL keeps all 128 of the master's vectors (spec/sgl/system.md,
 * "The exception vectors", #504). A service asks before it turns its interrupt on, so its interrupt never reaches
 * the BIOS's handler. The slave's table still gets Janus's handlers at the start, from the master: set from the
 * slave, the BIOS's call leaves the slave's table as it was (#26). On the slave this does nothing. Through the BIOS's
 * calls, as Janus writes every vector, and only when the vector holds another handler */
static inline void __always_inline
__cpu_intc_master_claim(cpu_intc_interrupt_t vector, cpu_intc_ihr_t ihr)
{
    if ((cpu_dual_executor_get() == CPU_MASTER) && (cpu_intc_ihr_get(vector) != ihr)) {
        cpu_intc_ihr_set(vector, ihr);
    }
}

extern void __cpu_init(void);
extern void __cpu_divu_init(void);
extern void __cpu_dual_restart(void);
extern void __cpu_dmac_init(void);
extern void __cpu_sci_init(void);
extern void __cpu_sci_stdio_init(void);
/* The master's TXI vector to cpu_sci.c's handler, which the FIFO below sends with (__cpu_intc_master_claim, #504) */
extern void __cpu_sci_txi_claim(void);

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

/* This CPU's FRC with cpu_perf_init's wraps above it, 48 bits, and the clock in force in hertz (cpu_perf.c): what
 * libc/sys/time.c's CLOCK_MONOTONIC counts with (#498) */
extern uint64_t __cpu_perf_count_wide_get(void);
extern uint32_t __cpu_perf_clock_hz_get(void);

/* An exception of the CPU that calls it: its crash, which doesn't return (cpu_init.c). `at` is what its saved PC
 * says, a CRASH_AT_* (crash/crash-asm.h) */
__noreturn extern void __exception_assert(const cpu_registers_t * restrict regs, const char * restrict exception_name,
  uint32_t at);

#endif /* !_CPU_INTERNAL_H_ */
