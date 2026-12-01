/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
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

void
__cpu_init(void)
{
    extern void __exception_illegal_instruction(void);
    extern void __exception_illegal_slot(void);
    extern void __exception_cpu_address_error(void);
    extern void __exception_dma_address_error(void);

    /* Both CPUs' hardware exceptions. The slave has a vector table of its own,
     * and its exceptions stayed the BIOS's, which says nothing (#368). The
     * master sets them both: set by the slave, the BIOS's call leaves the
     * slave's table as it was (#26) */
    static const struct {
        cpu_intc_interrupt_t vector;
        cpu_intc_ihr_t ihr;
    } exceptions[] = {
        { CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION, __exception_illegal_instruction },
        { CPU_INTC_INTERRUPT_ILLEGAL_SLOT,        __exception_illegal_slot        },
        { CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,   __exception_cpu_address_error   },
        { CPU_INTC_INTERRUPT_DMA_ADDRESS_ERROR,   __exception_dma_address_error   }
    };

    for (uint32_t i = 0; i < (sizeof(exceptions) / sizeof(exceptions[0])); i++) {
        cpu_intc_ihr_set(exceptions[i].vector, exceptions[i].ihr);
        cpu_intc_ihr_set(exceptions[i].vector + CPU_INTC_INTERRUPT_SLAVE_BASE, exceptions[i].ihr);
    }

    /* The master's NMI, which the slave asks for when it fails (#368) */
    __crash_init();

    /* Set the appropriate vector numbers for the on-chip peripheral
     * modules */
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->vcrwdt &= ~0x007F;
    cpu_ioregs->vcrwdt |= CPU_INTC_INTERRUPT_BSC;

    __cpu_divu_init();
    cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
    cpu_wdt_init(CPU_WDT_CLOCK_DIV_2);
    __cpu_sci_init();
    __cpu_sci_stdio_init();
    __cpu_dmac_init();
    /* The master's stack guard, and both CPUs' user break handlers (#194) */
    __cpu_ubc_init();

    cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_POLLING);
}

/* Every exception of either CPU comes here, with its registers (#25). The
 * text and the screen are kernel/crash's */
void __used
__exception_assert(const cpu_registers_t * restrict regs, const char * restrict exception_name, uint32_t at)
{
    __crash(regs, __crash_exception_title_put, exception_name, at);
}
