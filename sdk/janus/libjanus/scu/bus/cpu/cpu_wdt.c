/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 */

#include <sys/cdefs.h>

#include <stdio.h>

#include <bios-internal.h>

#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/wdt.h>

#include "cpu-internal.h"

static void _master_iti_handler(void);
static void _slave_iti_handler(void);

static void _iti_handler(cpu_wdt_ihr_t iti_ihr);

static cpu_wdt_ihr_t _iti_ihr_table[] = {
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER
};

static cpu_wdt_ihr_t *_iti_ihr_get(void);

void
cpu_wdt_init(cpu_wdt_clock_t clock_div)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* The master's only as the start's description says (sys_start.intc, #583) */
    if (__cpu_intc_start_writes()) {
        cpu_ioregs->vcrwdt &= ~0x7F00;
        cpu_ioregs->vcrwdt |= CPU_INTC_INTERRUPT_WDT_ITI << 8;
    }

    cpu_ioregs->wtcsrw = CPU_WDT_WTCSR(clock_div & 0x07);

    cpu_ioregs->rstcsrw = CPU_WDT_CLEAR_WOVF_RSTCSR;
    cpu_ioregs->rstcsrw = CPU_WDT_CLEAR_RSTCSR(0x00);

    const cpu_which_t which_cpu = cpu_dual_executor_get();

    if (which_cpu == CPU_MASTER) {
        /* The master's own are set when the service is asked for (__cpu_intc_master_claim, #504) */
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_WDT_ITI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _slave_iti_handler);
    }
}

void
cpu_wdt_timer_mode_set(cpu_wdt_mode_t mode, cpu_wdt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint8_t wtcr_bits;
    wtcr_bits = cpu_ioregs->wtcsrr;

    /* Clear OVF and TME bits */
    wtcr_bits &= ~0xA0;
    /* Set WTIT bit (timer mode) if necessary */
    wtcr_bits |= (mode & 0x1) << 4;

    cpu_ioregs->wtcsrw = CPU_WDT_WTCSR(wtcr_bits);

    cpu_ioregs->rstcsrw = CPU_WDT_CLEAR_WOVF_RSTCSR;
    cpu_ioregs->rstcsrw = CPU_WDT_CLEAR_RSTCSR(0x00);

    /* With or without a handler: in interval timer mode ITI has no enable bit of its own (TME starts it), and
     * Janus's handler is what clears its flag (#504) */
    __cpu_wdt_claim();

    cpu_wdt_ihr_t * const iti_ihr = _iti_ihr_get();

    *iti_ihr = __BIOS_DEFAULT_HANDLER;

    if (ihr != NULL) {
        *iti_ihr = ihr;
    }

    cpu_wdt_count_set(0);

    /* The interrupt reads the table, and the compiler never sees it called: kept before the setter returns, as
     * callback_set's slots (#741) */
    __compiler_membar();
}

static void __interrupt_handler
_master_iti_handler(void)
{
    _iti_handler(_iti_ihr_table[CPU_MASTER]);
}

void
__cpu_wdt_claim(void)
{
    __cpu_intc_master_claim(CPU_INTC_INTERRUPT_WDT_ITI, _master_iti_handler);
}

static void __interrupt_handler
_slave_iti_handler(void)
{
    _iti_handler(_iti_ihr_table[CPU_SLAVE]);
}

static void
_iti_handler(cpu_wdt_ihr_t iti_ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint8_t wtcr_bits;
    wtcr_bits = cpu_ioregs->wtcsrr;

    /* Clear OVF bit */
    wtcr_bits &= ~0x80;

    cpu_ioregs->wtcsrw = CPU_WDT_WTCSR(wtcr_bits);

    /* Reset RSTE bit when WTCNT overflows */
    /* cpu_ioregs->rstcsrw = CPU_WDT_CLEAR_RSTCSR(0x40); */

    /* User is responsible for resetting WDT count */
    iti_ihr();
}

static cpu_wdt_ihr_t *
_iti_ihr_get(void)
{
    const cpu_which_t which_cpu = cpu_dual_executor_get();

    return &_iti_ihr_table[which_cpu];
}
