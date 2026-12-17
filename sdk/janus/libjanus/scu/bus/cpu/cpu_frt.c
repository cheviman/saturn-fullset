/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com
 */

#include <sys/cdefs.h>

#include <stdio.h>

#include <bios.h>
#include <bios-internal.h>

#include <cpu/intc.h>
#include <cpu/dual.h>
#include <cpu/map.h>
#include <cpu/frt.h>

#include <vdp2/tvmd.h>

#include "cpu-internal.h"

static cpu_frt_ihr_t *_ihr_table_get(void);
static void _ocr_write(uint16_t count);

static void _frt_oci_handler(cpu_frt_ihr_t *ihr_table);
static void _frt_ovi_handler(cpu_frt_ihr_t *ihr_table);

static void _master_oci_handler(void);
static void _slave_oci_handler(void);

static void _master_ovi_handler(void);
static void _slave_ovi_handler(void);

#define IHR_INDEX_NONE 0
#define IHR_INDEX_OCBI 1
#define IHR_INDEX_OCAI 2
#define IHR_INDEX_OVI  3

// TIER's OVIE: the OVI interrupt's enable (SH7604 hardware manual 11.2.4, p. 300).
#define TIER_OVIE      0x02

static cpu_frt_ihr_t _master_ihr_table[] = {
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER
};

static cpu_frt_ihr_t _slave_ihr_table[] = {
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER,
    __BIOS_DEFAULT_HANDLER
};

static cpu_frt_ihr_t * const _ihr_tables[] = {
    _master_ihr_table,
    _slave_ihr_table
};

void
cpu_frt_init(uint8_t clock_div)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x8E;
    cpu_ioregs->ftcsr &= ~0x8F;

    /* The master's only as the start's description says (sys_start.intc, #583) */
    if (__cpu_intc_start_writes()) {
        cpu_ioregs->vcrc = (CPU_INTC_INTERRUPT_FRT_ICI << 8) | CPU_INTC_INTERRUPT_FRT_OCI;
        cpu_ioregs->vcrd = CPU_INTC_INTERRUPT_FRT_OVI << 8;

        cpu_frt_interrupt_priority_set(15);
    }

    /* Set internal clock (divisor) */
    cpu_ioregs->tcr &= ~0x83;
    cpu_ioregs->tcr |= clock_div & 0x03;

    cpu_frt_oca_clear();
    cpu_frt_ocb_clear();
    cpu_frt_ovi_clear();

    const cpu_which_t which_cpu = cpu_dual_executor_get();

    if (which_cpu == CPU_MASTER) {
        /* The master's own are set when the service is asked for (__cpu_intc_master_claim, #504) */
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_FRT_OCI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _slave_oci_handler);
        cpu_intc_ihr_set(CPU_INTC_INTERRUPT_FRT_OVI + CPU_INTC_INTERRUPT_SLAVE_BASE,
          _slave_ovi_handler);
    }

    cpu_frt_count_set(0);
}

// The FRT counts phi, the CPU clock, through TCR's divisor (CKS1-0), and phi is 26 or 28 MHz by the
// horizontal resolution (vdp2_tvmd_display_res_set) and a little slower on a PAL console: three things
// a game must not have to know to wait a millisecond (#37). Indexed [PAL][28 MHz][CKS].
//ok, 18-11-2026
uint16_t
cpu_frt_count_1ms_get(void)
{
    static const uint16_t counts_1ms[2][2][3] = {
        {
            { CPU_FRT_NTSC_320_8_COUNT_1MS, CPU_FRT_NTSC_320_32_COUNT_1MS, CPU_FRT_NTSC_320_128_COUNT_1MS },
            { CPU_FRT_NTSC_352_8_COUNT_1MS, CPU_FRT_NTSC_352_32_COUNT_1MS, CPU_FRT_NTSC_352_128_COUNT_1MS }
        },
        {
            { CPU_FRT_PAL_320_8_COUNT_1MS, CPU_FRT_PAL_320_32_COUNT_1MS, CPU_FRT_PAL_320_128_COUNT_1MS },
            { CPU_FRT_PAL_352_8_COUNT_1MS, CPU_FRT_PAL_352_32_COUNT_1MS, CPU_FRT_PAL_352_128_COUNT_1MS }
        }
    };

    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t clock_div = cpu_ioregs->tcr & 0x03;

    if (clock_div == CPU_FRT_CLOCK_DIV_RISING_EDGE) {
        return 0;
    }

    const uint32_t pal = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? 1 : 0;
    const uint32_t clock_28mhz = (bios_clock_speed_get() == CPU_CLOCK_SPEED_28MHZ) ? 1 : 0;

    return counts_1ms[pal][clock_28mhz][clock_div];
}

void
cpu_frt_oca_set(uint16_t count, cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* Disable interrupt */
    cpu_ioregs->tier &= ~0x08;
    cpu_ioregs->ftcsr &= ~0x08;

    /* Select OCRA register and select output compare A match */
    cpu_ioregs->tocr &= ~0x12;
    _ocr_write(0);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    /* The handler before the interrupt is turned on below, and kept: the interrupt reads it, and the compiler
     * never sees it called, so without the barrier the store could come after the enable's write or go as dead
     * (#741, as callback_set's slots) */
    ihr_table[IHR_INDEX_OCAI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        cpu_ioregs->tocr &= ~0x10;
        _ocr_write(count);

        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        /* Compare on match A */
        cpu_ioregs->tocr |= 0x02;
        cpu_ioregs->tier |= 0x08;
    }
}

void
cpu_frt_ocb_set(uint16_t count, cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* Disable interrupt */
    cpu_ioregs->tier &= ~0x04;
    cpu_ioregs->ftcsr &= ~0x04;

    /* Select output compare B match */
    cpu_ioregs->tocr &= ~0x01;

    /* Select OCRB register */
    cpu_ioregs->tocr |= 0x10;
    _ocr_write(0);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    /* The handler before the interrupt is turned on below, and kept: the interrupt reads it, and the compiler
     * never sees it called, so without the barrier the store could come after the enable's write or go as dead
     * (#741, as callback_set's slots) */
    ihr_table[IHR_INDEX_OCBI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        _ocr_write(count);

        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        cpu_ioregs->tocr |= 0x01;
        cpu_ioregs->tier |= 0x04;
    }
}

void
cpu_frt_ovi_set(cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x02;
    cpu_ioregs->ftcsr &= ~0x02;

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    /* The handler before the interrupt is turned on below, and kept: the interrupt reads it, and the compiler
     * never sees it called, so without the barrier the store could come after the enable's write or go as dead
     * (#741, as callback_set's slots) */
    ihr_table[IHR_INDEX_OVI] = (ihr != NULL) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if (ihr != NULL) {
        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OVI, _master_ovi_handler);

        cpu_ioregs->tier |= 0x02;
    }
}

cpu_frt_ihr_t
cpu_frt_ovi_get(void)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    // cpu_frt_ovi_set turns it on with a handler.
    if ((cpu_ioregs->tier & TIER_OVIE) == 0) {
        return NULL;
    }

    const cpu_frt_ihr_t ihr = _ihr_table_get()[IHR_INDEX_OVI];

    return (ihr == __BIOS_DEFAULT_HANDLER) ? NULL : ihr;
}

static void __interrupt_handler
_master_oci_handler(void)
{
    _frt_oci_handler(_master_ihr_table);
}

static void __interrupt_handler
_slave_oci_handler(void)
{
    _frt_oci_handler(_slave_ihr_table);
}

static void
_frt_oci_handler(cpu_frt_ihr_t *ihr_table)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t ftcsr_bits = cpu_ioregs->ftcsr;

    /* Disable OCA or OCB interrupt (or neither), invoke the callback and
     * enable interrupt again */

    const uint32_t ocf_bits = ftcsr_bits & 0x0C;

    cpu_ioregs->tier &= ~ocf_bits;
    cpu_ioregs->ftcsr = ftcsr_bits & ~0x0C;

    ihr_table[(ocf_bits & 0x08) >> 2]();
    ihr_table[(ocf_bits & 0x04) >> 2]();

    cpu_ioregs->tier |= ocf_bits;
}

static void __interrupt_handler
_master_ovi_handler(void)
{
    _frt_ovi_handler(_master_ihr_table);
}

static void __interrupt_handler
_slave_ovi_handler(void)
{
    _frt_ovi_handler(_slave_ihr_table);
}

static void
_frt_ovi_handler(cpu_frt_ihr_t *ihr_table)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->tier &= ~0x02;
    cpu_ioregs->ftcsr &= ~0x02;

    ihr_table[IHR_INDEX_OVI]();

    cpu_ioregs->tier |= 0x02;
}

// OCRA or OCRB, whichever TOCR's OCRS picks: they share the two addresses. Their writes go through TEMP as FRC's
// (#837, cpu/frt.h).
static void
_ocr_write(uint16_t count)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t i_bits = __cpu_frt_temp_lock();

    cpu_ioregs->ocrah = (uint8_t)(count >> 8);
    cpu_ioregs->ocral = (uint8_t)(count & 0xFF);

    __cpu_frt_temp_unlock(i_bits);
}

static cpu_frt_ihr_t *
_ihr_table_get(void)
{
    const cpu_which_t which_cpu = cpu_dual_executor_get();

    return _ihr_tables[which_cpu];
}
