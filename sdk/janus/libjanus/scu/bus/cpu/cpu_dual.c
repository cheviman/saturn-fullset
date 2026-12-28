/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 */

#include <sys/cdefs.h>

#include <picotls.h>

#include <cpu/cache.h>
#include <cpu/divu.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/instructions.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/registers.h>
#include <cpu/wdt.h>

#include <smpc/smc.h>

#include <cpu-internal.h>

extern void __slave_polling_entry_trampoline(void);
extern void __slave_ici_entry_trampoline(void);

/* kernel/crash/crash.c: takes the slave's crash if it has failed (#25) */
extern void __crash_slave_check(void);

typedef void (*slave_entry_t)(void);

static void _slave_init(void);
static void _slave_start(void);

static void _master_ici_handler(void);
static void _slave_ici_handler(void);

static void _default_entry(void);

/* Both entries are volatile so their writes stay in order with the notifications, which are volatile writes
 * (MINIT, SINIT, TIER): GCC keeps volatile accesses in their order but moves an ordinary write past them, and with
 * LTO it moved cpu_dual_slave_set's write past cpu_dual_slave_notify, and dropped the first of two writes with only
 * volatile accesses between them, so the slave ran the entry it had (#391) */
static cpu_dual_master_entry_t volatile _master_entry = _default_entry;
static cpu_dual_slave_entry_t volatile _slave_entry __uncached = _default_entry;

/* FTCSR's ICF (SH7604 hardware manual 11.2.5, p. 301): the input capture flag a notification sets */
#define FTCSR_ICF 0x80
/* Its OVF (the same, p. 302): FRC has gone round, every 65536 counts: some 20 ms at _slave_init's divisor of 8 */
#define FTCSR_OVF 0x02
/* TIER's OVIE (11.2.4, p. 300): the overflow has its interrupt, whose handler clears OVF */
#define TIER_OVIE 0x02
/* The turns from one look to the next (#992) where OVF can't tell the time: about 0.1 ms */
#define SLAVE_LOOK_TURNS 256
/* The master's reads of _slave_ready while the slave starts, at most (#1089), for a slave that never sets it: some 11 ms
 * on the native, where the slave sets it some 3,200 cycles after SSHON */
#define SLAVE_READY_READS 20000

/* What the slave looks at in its wait with no notification: the job system's queue (cpu_job.c). A notification is
 * nothing but its flag, and a flag that is lost would leave the job it was for never taken (#992). NULL for nothing */
static void (* volatile _slave_look)(void) __uncached = NULL;

/* Whether the slave's start is past clearing FTCSR's ICF (cpu_frt_init in _slave_init): a notification sent before that
 * could be lost (#1089). Cleared by the master before SSHON, set by the slave */
static volatile uint32_t _slave_ready __uncached = 0;

/* The communication mode cpu_dual_comm_mode_set set last, for __cpu_dual_restart */
static cpu_dual_comm_mode_t _comm_mode = CPU_DUAL_ENTRY_POLLING;

static slave_entry_t _slave_entry_table[] = {
    &__slave_polling_entry_trampoline,
    &__slave_ici_entry_trampoline
};

void
cpu_dual_comm_mode_set(cpu_dual_comm_mode_t mode)
{
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    cpu_dual_master_clear();
    cpu_dual_slave_clear();

    _comm_mode = mode;

    _slave_start();

    cpu_intc_mask_set(sr_mask);
}

/* The boot ROM's clock change routine leaves the slave off ("Slave SH-2:
 * OFF", SMPC User's Manual ST-169-R1, CKCHG352 p.30, CKCHG320 p.31) and the
 * master back from it with its FRT input capture interrupt on, where
 * cpu_dual_master_set left it as its entry says (TIER = 0x81 at main's start
 * on the native, #238): the slave is started again with the entry and the
 * mode it had, and the master's ICI set again by its entry, so a notify is
 * answered as before the clock change. Work RAM is retained (the same
 * remarks), so the entries are; the vectors are set again all the same */
void
__cpu_dual_restart(void)
{
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(15);

    /* Read once, with interrupts masked as before: the entry is volatile (#391) */
    const cpu_dual_master_entry_t master_entry = _master_entry;

    cpu_dual_master_set((master_entry == _default_entry) ? NULL : master_entry);

    _slave_start();

    cpu_intc_mask_set(sr_mask);
}

static void
_slave_start(void)
{
    /* The master's ICI is set by cpu_dual_master_set when it gets an entry (__cpu_intc_master_claim, #504) */
    smpc_smc_sshoff_call();

    __cpu_dual_slave_stopped();

    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE + CPU_INTC_INTERRUPT_FRT_ICI,
      _slave_ici_handler);

    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_ENTRY,
      _slave_entry_table[_comm_mode & 0x01]);

    _slave_ready = 0;

    smpc_smc_sshon_call();

    /* The slave is still in the boot ROM or early in _slave_init when SSHON is done: nothing is to be sent to it until
     * it says its input capture flag is its own again. With a limit, for a slave that never does */
    for (uint32_t reads = SLAVE_READY_READS; (reads != 0) && (_slave_ready == 0); reads--) {
    }
}

void
cpu_dual_master_set(cpu_dual_master_entry_t entry)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x80;
    cpu_ioregs->ftcsr &= ~0x80;

    /* One write: a volatile entry would otherwise be _default_entry in memory for a moment (#391) */
    _master_entry = (entry != NULL) ? entry : _default_entry;

    if (entry != NULL) {
        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_ICI, _master_ici_handler);

        cpu_ioregs->tier |= 0x80;
    }
}

void
cpu_dual_slave_set(cpu_dual_slave_entry_t entry)
{
    /* One write, in memory before any volatile access after this call (#391) */
    _slave_entry = (entry != NULL) ? entry : _default_entry;
}

void
__cpu_dual_slave_look_set(void (*look)(void))
{
    _slave_look = look;
}

static inline void __always_inline
_slave_look_call(void)
{
    void (* const look)(void) = _slave_look;

    if (look != NULL) {
        look();
    }
}

/* cpu_dual_notification_wait's loop, with a look now and then (#992). The turns of a wait have to leave every register as
 * it was: an emulator skips a loop it can prove does nothing, and one with a count in it runs whole, some 300,000
 * instructions a frame of a slave with no work (#1113). So the look comes with the timer's overflow, and a lost
 * notification costs up to 20 ms. A program that takes the overflow's interrupt on the slave (cpu_perf_init there) has
 * its handler clear the flag first: then, and only then, the turns are counted */
static inline void __always_inline
_slave_notification_wait(volatile cpu_ioregs_t *cpu_ioregs)
{
    while (true) {
        if ((cpu_ioregs->tier & TIER_OVIE) == 0) {
            uint8_t flags;

            do {
                flags = cpu_ioregs->ftcsr;
            } while ((flags & (FTCSR_ICF | FTCSR_OVF)) == 0);

            if ((flags & FTCSR_ICF) != 0) {
                return;
            }

            cpu_ioregs->ftcsr &= ~FTCSR_OVF;
        } else {
            for (uint32_t turns = SLAVE_LOOK_TURNS; turns != 0; turns--) {
                if ((cpu_ioregs->ftcsr & FTCSR_ICF) != 0) {
                    return;
                }
            }
        }

        _slave_look_call();
    }
}

void __noreturn __aligned(16) __used
    __slave_polling_entry(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    _slave_init();

    while (true) {
        _slave_notification_wait(cpu_ioregs);

        cpu_ioregs->ftcsr &= ~FTCSR_ICF;

        _slave_entry();
    }
}

void __noreturn __aligned(16) __used
    __slave_ici_entry(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    _slave_init();

    cpu_ioregs->tier |= 0x80;

    while (true) {
        for (uint32_t turns = SLAVE_LOOK_TURNS; turns != 0; turns--) {
            cpu_instr_nop();
        }

        /* What the look runs, the entry runs too, from the notification's interrupt: never one inside the other */
        cpu_intc_mask_set(15);

        _slave_look_call();

        cpu_intc_mask_set(14);
    }
}

static void
_slave_init(void)
{
    extern char __slave_tls[];

    cpu_intc_mask_set(15);

    /* The slave's own thread-local block (janus.x), so picolibc's state (errno among it) on the slave isn't
     * the master's: .tdata copied, .tbss zeroed, and GBR at it, before anything else runs here (#48) */
    _init_tls(__slave_tls);
    _set_tls(__slave_tls);

    __cpu_divu_init();
    cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
    /* cpu_frt_init is the last to clear FTCSR's ICF: from here on a notification stays in it until the slave takes it,
     * in either mode, as ICI's interrupt is asked for by the flag (#1089). Not at the end of the init: that comes after
     * the SCI's wait of a bit time (__cpu_sci_stdio_init), and the master would wait some 17,000 cycles a start */
    _slave_ready = 1;
    cpu_wdt_init(CPU_WDT_CLOCK_DIV_2);
    __cpu_dmac_init();
    /* The slave's own SCI, so its stdout goes out too (#48) */
    __cpu_sci_stdio_init();
    /* The slave's own user break controller: its stack guard (#194) */
    __cpu_ubc_init();

    /* SCU interrupts 0x41 (H-BLANK-IN, IRL2) and 0x41 (V-BLANK-IN, IRL6)
     * can only be masked is by setting the priority level to 14.
     *
     * In the case where an interrupt does need to be raised, for example
     * the CPU-FRT ICI interrupt, then its priority level must be set to 15
     * through the CPU(IPRA) and CPU(IPRB) I/O registers */
    cpu_intc_mask_set(14);

    cpu_cache_purge();
}

static void __interrupt_handler
_master_ici_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x80;
    cpu_ioregs->ftcsr &= ~0x80;

    /* A slave that failed in a program with an NMI handler of its own tells
     * the master with this notification once its NMIs go unanswered
     * (kernel/crash/crash.c, _master_ask). It is the slave's crash, not one
     * of the program's notifications: the crash is taken here, and the
     * program's entry never runs for it (#25) */
    __crash_slave_check();

    _master_entry();

    cpu_ioregs->tier |= 0x80;
}

static void __interrupt_handler
_slave_ici_handler(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x80;
    cpu_ioregs->ftcsr &= ~0x80;

    _slave_entry();

    cpu_ioregs->tier |= 0x80;
}

static void
_default_entry(void)
{
}
