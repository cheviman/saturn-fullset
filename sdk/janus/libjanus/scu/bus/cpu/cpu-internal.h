/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _CPU_INTERNAL_H_
#define _CPU_INTERNAL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <scu-internal.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/registers.h>

#include <sys/init.h>

/* Whether this CPU's on-chip modules write Janus's vector numbers in their VCRs and Janus's levels in IPRA and IPRB
 * as they start: the slave's always, the master's as the start's description says (sys_start.intc, sys/init.h,
 * #583). With SYS_START_INTC_BIOS the master's stay as the BIOS left them and each service writes its own number
 * when it is asked for (__cpu_intc_master_claim) */
static inline bool __always_inline
__cpu_intc_start_writes(void)
{
    return ((cpu_dual_executor_get() != CPU_MASTER) || (sys_start.intc == SYS_START_INTC_JANUS));
}

/* The master's VCR field that holds a source's vector number set to the one Janus gives it (cpu/intc.h), when it
 * holds another: each field is 7 bits (SH7604 hardware manual 5.3.3-5.3.7, pp. 91-94: VCRWDT's WITV and BCMV, VCRA's
 * SERV and SRXV, VCRB's STXV and STEV, VCRC's FICV and FOCV, VCRD's FOVV; 9.2.5, p. 241: VCRDMA0 and VCRDMA1; 10.2.4,
 * p. 291: VCRDIV), in bits 14-8 or 6-0 of a 16-bit register or 6-0 of a 32-bit one. With SYS_START_INTC_JANUS the
 * start wrote them already, and this only reads (#583). vector is a constant where it is called, so the switch goes */
#define CPU_INTC_VCR_FIELD      0x7F
#define CPU_INTC_VCR_HIGH_SHIFT 8

static inline void __always_inline
__cpu_intc_master_vcr_set(cpu_intc_interrupt_t vector)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    volatile uint16_t *vcr16 = NULL;
    volatile uint32_t *vcr32 = NULL;
    uint32_t shift = 0;

    switch (vector) {
    case CPU_INTC_INTERRUPT_SCI_ERI:  vcr16 = &cpu_ioregs->vcra;   shift = CPU_INTC_VCR_HIGH_SHIFT; break;
    case CPU_INTC_INTERRUPT_SCI_RXI:  vcr16 = &cpu_ioregs->vcra;   break;
    case CPU_INTC_INTERRUPT_SCI_TXI:  vcr16 = &cpu_ioregs->vcrb;   shift = CPU_INTC_VCR_HIGH_SHIFT; break;
    case CPU_INTC_INTERRUPT_SCI_TEI:  vcr16 = &cpu_ioregs->vcrb;   break;
    case CPU_INTC_INTERRUPT_FRT_ICI:  vcr16 = &cpu_ioregs->vcrc;   shift = CPU_INTC_VCR_HIGH_SHIFT; break;
    case CPU_INTC_INTERRUPT_FRT_OCI:  vcr16 = &cpu_ioregs->vcrc;   break;
    case CPU_INTC_INTERRUPT_FRT_OVI:  vcr16 = &cpu_ioregs->vcrd;   shift = CPU_INTC_VCR_HIGH_SHIFT; break;
    case CPU_INTC_INTERRUPT_WDT_ITI:  vcr16 = &cpu_ioregs->vcrwdt; shift = CPU_INTC_VCR_HIGH_SHIFT; break;
    case CPU_INTC_INTERRUPT_BSC:      vcr16 = &cpu_ioregs->vcrwdt; break;
    case CPU_INTC_INTERRUPT_DMAC0:    vcr32 = &cpu_ioregs->vcrdma0; break;
    case CPU_INTC_INTERRUPT_DMAC1:    vcr32 = &cpu_ioregs->vcrdma1; break;
    case CPU_INTC_INTERRUPT_DIVU_OVFI: vcr32 = &cpu_ioregs->vcrdiv; break;
    default:
        return;
    }

    if (vcr16 != NULL) {
        const uint16_t value = *vcr16;

        if (((value >> shift) & CPU_INTC_VCR_FIELD) != (uint32_t)vector) {
            *vcr16 = (uint16_t)((value & ~(CPU_INTC_VCR_FIELD << shift)) | ((uint32_t)vector << shift));
        }
    } else if ((*vcr32 & CPU_INTC_VCR_FIELD) != (uint32_t)vector) {
        *vcr32 = (uint32_t)vector;
    }
}

/* A vector of the master's on-chip modules (SCI, FRT, WDT, DMAC, DIVU: 0x60-0x66, 0x68, 0x6C-0x6E, the numbers
 * Janus gives their VCRs) is Janus's from the call that asks for its service on, not from Janus's start: so a program
 * that asks for none of them keeps the BIOS's there, as SGL keeps all 128 of the master's vectors (spec/sgl/system.md,
 * "The exception vectors", #504). A service asks before it turns its interrupt on, so its interrupt never reaches
 * the BIOS's handler. The slave's table still gets Janus's handlers at the start, from the master: set from the
 * slave, the BIOS's call leaves the slave's table as it was (#26). On the slave this does nothing. Through the BIOS's
 * calls, as Janus writes every vector, and only when the vector holds another handler. The source's VCR too, which
 * the start leaves as the BIOS had it with SYS_START_INTC_BIOS (#583): the BIOS's VCRDMA0 and VCRDMA1 hold 6D and 6C
 * where Janus's DMAC0 and DMAC1 are 6C and 6D (native, BIOS 1.01a (U), sdk/tests/start_options) */
static inline void __always_inline
__cpu_intc_master_claim(cpu_intc_interrupt_t vector, cpu_intc_ihr_t ihr)
{
    if (cpu_dual_executor_get() != CPU_MASTER) {
        return;
    }

    __cpu_intc_master_vcr_set(vector);

    if (cpu_intc_ihr_get(vector) != ihr) {
        cpu_intc_ihr_set(vector, ihr);
    }
}

/* Whether the master's CPU exceptions go to Janus's exception screen: the start's description's choice
 * (sys_start.exceptions), or sys_crash_screen_set's (cpu_init.c, #583) */
extern bool __cpu_crash_screen(void);

/* For a handler of cpu_frt_oca_set's or cpu_frt_ocb_set's on the master: the interrupt mask of what it interrupted, so
 * one that takes long can leave another handler end first (#996) */
extern uint8_t __cpu_frt_oci_level_get(void);

extern void __cpu_init(void);
extern void __cpu_divu_init(void);
extern void __cpu_dual_restart(void);
/* What the slave calls now and then while it waits for a notification (#992): the job system's look at its queue, so a
 * notification that is lost doesn't leave a job never taken. cpu_job.c declares it by itself, as its test controls do */
extern void __cpu_dual_slave_look_set(void (*look)(void));

/* The locks both CPUs take given back, by the master once the slave is stopped (#793): callback-list.c's, and
 * atomic.c's, weak, so a program with no atomic links none of atomic.c and has no lock to give back */
extern void __callback_lock_abandon(void);
extern void __atomic_lock_abandon(void) __weak;

/* A slave stopped while it holds a lock both CPUs take leaves it taken, and the master's next take waits for good
 * (#793). Called by the master on every stop path of Janus's once the slave is off: SSHOFF in cpu_dual.c's _slave_start
 * (cpu_dual_comm_mode_set, __cpu_dual_restart), the clock change (__vdp2_tvmd_clock_set), the reset of the crash screen
 * (__reset). Inline, so a stop path outside cpu_dual.c doesn't link cpu_dual.c for it (a program may link a cpu_dual
 * of its own: sdk/tests/cpu_dual_entry's control) */
static inline void __always_inline
__cpu_dual_slave_stopped(void)
{
    __callback_lock_abandon();

    if (__atomic_lock_abandon != NULL) {
        __atomic_lock_abandon();
    }
}
extern void __cpu_dmac_init(void);
extern void __cpu_sci_init(void);
extern void __cpu_sci_stdio_init(void);
/* Around the boot ROM's clock change (__vdp2_tvmd_clock_set, #1079): stdout's line goes on at the new clock's divisor.
 * The first gives what the second takes. The slave sets its own at its next start */
extern uint8_t __cpu_sci_stdio_clock_before(void);
extern void __cpu_sci_stdio_clock_after(uint8_t scr);
/* The master's TXI vector to cpu_sci.c's handler, which the FIFO below sends with (__cpu_intc_master_claim, #504) */
extern void __cpu_sci_txi_claim(void);

/* What the SDK sends through the SCI of the CPU that calls (cpu_sci_tx.c, #26). These are the only ones that write
 * its TDR: anything else would put its characters inside a line */

/* A line, its newline included, into the CPU's FIFO, which TXI sends: it never waits, and a line that doesn't fit is
 * discarded and counted, and an error line with how many goes out before any newer line. From any interrupt level */
extern void __cpu_sci_tx_line_put(const char *line, uint32_t length);
/* One character of stdout or stderr (stdio.c): it waits for the FIFO's characters before it, and for TDR, so a working SCI
 * loses none. One that doesn't free TDR in the time of two characters isn't sending (an external clock with nothing driving
 * it, an emulator with no SCI): the character is lost, and so are the next ones, with no wait, until TDRE is 1 again (#1117) */
extern void __cpu_sci_tx_char_put(char ch);
/* TXI's handler (cpu_sci.c) calls it first: true when the interrupt was the FIFO's, and it is done. Weak there, so a
 * program with nothing that sends links none of cpu_sci_tx.c */
extern bool __cpu_sci_tx_interrupt(void);
/* Sends what the FIFO holds by polling, at whatever interrupt level, and waits until the last character has left.
 * It gives up on an SCI whose clock doesn't run. For a CPU about to stop: _exit and abort name it as weak, so a
 * program with nothing in it to fill a FIFO links none */
extern void __cpu_sci_tx_flush(void);
/* The same when nothing else is to run, with interrupts masked: also while the PC link has the SCI, when the flush leaves
 * the FIFO to the PC */
extern void __cpu_sci_tx_last(void);
/* A crash's text, an assert's or an exception's (#25): call it as the crash starts, before anything else it does,
 * the screen included, since it needs nothing but this CPU and its SCI. It masks every interrupt and leaves them
 * masked, sends the lines still in the FIFO (the overflow line too) and then the text, by polling, and returns once
 * the last character has left. It may be called again for more text, and it gives up on an SCI whose clock doesn't
 * run, so the caller always goes on to the screen */
extern void __cpu_sci_tx_crash_puts(const char *text);
/* The master's SCI for the PC link alone (kernel/link/pc_link.c, #1076), after what the FIFO holds has left: from take to
 * give the master's lines and stdout's characters stay in the FIFO, which is the first power of two bytes of data when it
 * is larger than the FIFO's own (#1080). What is still there at give goes out as text, the oldest lines lost when they
 * don't fit in the FIFO's own; a crash's text too, after the last 1024 bytes. From the master only */
extern void __cpu_sci_tx_take(char *data, uint32_t size);
extern void __cpu_sci_tx_give(void);
/* What the PC asks for: it has what is before position, a count that only goes up, and room more bytes fit in the answer.
 * How many go, and the position of the first in first: position, or the oldest there is when it isn't in the FIFO. Those
 * bytes stay until a call with a later position. At any level */
extern uint32_t __cpu_sci_tx_taken_start(uint32_t position, uint32_t room, uint32_t *first);
extern uint8_t __cpu_sci_tx_taken_byte(uint32_t position);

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
