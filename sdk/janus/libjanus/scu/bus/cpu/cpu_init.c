/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 *
 * Modified:     09-12-2026 (Sebastian Toyos: the master's exceptions and VCRWDT's BSC number as the start's
 *               description says, and sys_crash_screen_set, #583)
 */

#include <sys/cdefs.h>

#include <bios.h>

#include <cpu/divu.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/registers.h>
#include <cpu/wdt.h>

#include <internal.h>
#include <cpu-internal.h>

#include <crash/crash-internal.h>

#include <sys/init.h>

extern void __exception_illegal_instruction(void);
extern void __exception_illegal_slot(void);
extern void __exception_cpu_address_error(void);
extern void __exception_dma_address_error(void);

/* Both CPUs' hardware exceptions (SH7604 hardware manual, table 4.3, pp. 67-68). The slave has a vector table of
 * its own, and its exceptions stayed the BIOS's, which says nothing (#368). The master sets them both: set by the
 * slave, the BIOS's call leaves the slave's table as it was (#26) */
static const struct {
    cpu_intc_interrupt_t vector;
    cpu_intc_ihr_t ihr;
} _exceptions[] = {
    { CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION, __exception_illegal_instruction },
    { CPU_INTC_INTERRUPT_ILLEGAL_SLOT,        __exception_illegal_slot        },
    { CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,   __exception_cpu_address_error   },
    { CPU_INTC_INTERRUPT_DMA_ADDRESS_ERROR,   __exception_dma_address_error   }
};

#define EXCEPTION_COUNT (sizeof(_exceptions) / sizeof(_exceptions[0]))

/* sys_crash_screen_set asked for Janus's exception screen; and the master's chips have started, so it is there */
static bool _crash_screen_asked;
static bool _master_started;

bool
__cpu_crash_screen(void)
{
    return (_crash_screen_asked || (sys_start.exceptions == SYS_START_EXCEPTIONS_SCREEN));
}

void
__cpu_init(void)
{
    /* SYS_START_EXCEPTIONS_BIOS (#583): the master's 4, 6, 9 and 10 stay the BIOS's, and so do its NMI (__crash_init)
     * and its user break, 12 (__cpu_ubc_init) */
    const bool screen = __cpu_crash_screen();

    for (uint32_t i = 0; i < EXCEPTION_COUNT; i++) {
        if (screen) {
            cpu_intc_ihr_set(_exceptions[i].vector, _exceptions[i].ihr);
        }
        cpu_intc_ihr_set(_exceptions[i].vector + CPU_INTC_INTERRUPT_SLAVE_BASE, _exceptions[i].ihr);
    }

    /* The master's NMI, which the slave asks for when it fails (#368) */
    __crash_init(screen);

    /* Set the appropriate vector numbers for the on-chip peripheral
     * modules: VCRWDT's BCMV here, the others in each module's start
     * (SYS_START_INTC_BIOS leaves them, #583) */
    if (__cpu_intc_start_writes()) {
        volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

        cpu_ioregs->vcrwdt &= ~0x007F;
        cpu_ioregs->vcrwdt |= CPU_INTC_INTERRUPT_BSC;
    }

    __cpu_divu_init();
    /* The start's description's clock (#1055) */
    cpu_frt_init(sys_start.frt_clock_div);
    cpu_wdt_init(CPU_WDT_CLOCK_DIV_2);
    __cpu_sci_init();
    __cpu_sci_stdio_init();
    __cpu_dmac_init();
    /* The master's stack guard, and both CPUs' user break handlers (#194) */
    __cpu_ubc_init();

    cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_POLLING);

    _master_started = true;
}

void
sys_crash_screen_set(void)
{
    _crash_screen_asked = true;

    /* Before the chips start, __cpu_init puts them there; after, now: the four exceptions, the NMI and the user break
     * with the stack guard, as __cpu_init does with SYS_START_EXCEPTIONS_SCREEN */
    if (!_master_started) {
        return;
    }

    for (uint32_t i = 0; i < EXCEPTION_COUNT; i++) {
        if (cpu_intc_ihr_get(_exceptions[i].vector) != _exceptions[i].ihr) {
            cpu_intc_ihr_set(_exceptions[i].vector, _exceptions[i].ihr);
        }
    }

    __crash_nmi_set();
    __cpu_ubc_init();
}

/* Every exception of either CPU comes here, with its registers (#25). The
 * text and the screen are kernel/crash's */
void __used
__exception_assert(const cpu_registers_t * restrict regs, const char * restrict exception_name, uint32_t at)
{
    __crash(regs, __crash_exception_title_put, exception_name, at);
}
