/*
 * cpu_dual_before_391.c: sdk/tests/cpu_dual_entry's control (#391), libjanus's scu/bus/cpu/cpu_dual.c as it was
 * at 63de62c5, before #391 made its entries volatile, unchanged below this comment. The program that links it
 * defines every symbol cpu_dual.o does, so ld never takes that member from libjanus.
 */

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

typedef void (*slave_entry_t)(void);

static void _slave_init(void);
static void _slave_start(void);

static void _master_ici_handler(void);
static void _slave_ici_handler(void);

static void _default_entry(void);

static cpu_dual_master_entry_t _master_entry = _default_entry;
static cpu_dual_slave_entry_t _slave_entry __uncached = _default_entry;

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

    cpu_dual_master_set((_master_entry == _default_entry) ? NULL : _master_entry);

    _slave_start();

    cpu_intc_mask_set(sr_mask);
}

static void
_slave_start(void)
{
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_FRT_ICI, _master_ici_handler);

    smpc_smc_sshoff_call();

    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE + CPU_INTC_INTERRUPT_FRT_ICI,
      _slave_ici_handler);

    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_ENTRY,
      _slave_entry_table[_comm_mode & 0x01]);

    smpc_smc_sshon_call();
}

void
cpu_dual_master_set(cpu_dual_master_entry_t entry)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x80;
    cpu_ioregs->ftcsr &= ~0x80;

    _master_entry = _default_entry;

    if (entry != NULL) {
        _master_entry = entry;

        cpu_ioregs->tier |= 0x80;
    }
}

void
cpu_dual_slave_set(cpu_dual_slave_entry_t entry)
{
    _slave_entry = _default_entry;

    if (entry != NULL) {
        _slave_entry = entry;
    }
}

void __noreturn __aligned(16) __used
    __slave_polling_entry(void)
{
    _slave_init();

    while (true) {
        cpu_dual_notification_wait();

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
