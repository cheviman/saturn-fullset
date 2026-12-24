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
// TIER's OCIAE and OCIBE: the OCIA and OCIB interrupts' enables (the same, p. 300).
#define TIER_OCIAE     0x08
#define TIER_OCIBE     0x04
// FTCSR's OCFA and OCFB: compare match A's and B's flags, cleared by writing 0 (11.2.5, p. 301).
#define FTCSR_OCFA     0x08
#define FTCSR_OCFB     0x04
// TOCR's OCRS, which of OCRA and OCRB the shared address reaches (0 OCRA, 1 OCRB), and OLVLA and OLVLB, the level each
// compare match puts on its output pin (11.2.7, p. 303).
#define TOCR_OCRS      0x10
#define TOCR_OLVLA     0x02
#define TOCR_OLVLB     0x01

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

/* SR as the master's last compare match interrupt found it */
static uint32_t _master_oci_sr;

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

// OCRA and OCRB share one address, and TOCR's OCRS picks the one it reaches (SH7604 hardware manual 11.2.7, p. 303;
// 11.2, p. 297, note 2). So the select and the write it is for, with the read-modify-writes of TIER, FTCSR and TOCR
// around them, run under one mask (#854): a handler that calls the other compare's function between them leaves
// OCRS at its own register, and the write goes there; and a handler's change to TIER or TOCR made between one of
// these reads and its write is written over. sdk/tests/frt_temp's frt_ocrs disc measures it. The claim stays outside:
// the interrupt is not turned on until the second block's TIER write.
void
cpu_frt_oca_set(uint16_t count, cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint32_t i_bits = __cpu_frt_temp_lock();

    /* Disable interrupt */
    cpu_ioregs->tier &= ~TIER_OCIAE;
    cpu_ioregs->ftcsr &= ~FTCSR_OCFA;

    /* Select OCRA, and 0 output on compare match A */
    cpu_ioregs->tocr &= ~(TOCR_OCRS | TOCR_OLVLA);
    _ocr_write(0);

    __cpu_frt_temp_unlock(i_bits);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    /* The handler before the interrupt is turned on below, and kept: the interrupt reads it, and the compiler
     * never sees it called, so without the barrier the store could come after the enable's write or go as dead
     * (#741, as callback_set's slots) */
    ihr_table[IHR_INDEX_OCAI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        i_bits = __cpu_frt_temp_lock();

        cpu_ioregs->tocr &= ~TOCR_OCRS;
        _ocr_write(count);

        /* 1 output on compare match A */
        cpu_ioregs->tocr |= TOCR_OLVLA;
        cpu_ioregs->tier |= TIER_OCIAE;

        __cpu_frt_temp_unlock(i_bits);
    }
}

// The same as cpu_frt_oca_set's, for OCRB (#854).
void
cpu_frt_ocb_set(uint16_t count, cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    uint32_t i_bits = __cpu_frt_temp_lock();

    /* Disable interrupt */
    cpu_ioregs->tier &= ~TIER_OCIBE;
    cpu_ioregs->ftcsr &= ~FTCSR_OCFB;

    /* 0 output on compare match B */
    cpu_ioregs->tocr &= ~TOCR_OLVLB;

    /* Select OCRB */
    cpu_ioregs->tocr |= TOCR_OCRS;
    _ocr_write(0);

    __cpu_frt_temp_unlock(i_bits);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    /* The handler before the interrupt is turned on below, and kept: the interrupt reads it, and the compiler
     * never sees it called, so without the barrier the store could come after the enable's write or go as dead
     * (#741, as callback_set's slots) */
    ihr_table[IHR_INDEX_OCBI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        i_bits = __cpu_frt_temp_lock();

        cpu_ioregs->tocr |= TOCR_OCRS;
        _ocr_write(count);

        /* 1 output on compare match B */
        cpu_ioregs->tocr |= TOCR_OLVLB;
        cpu_ioregs->tier |= TIER_OCIBE;

        __cpu_frt_temp_unlock(i_bits);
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
    /* What the interrupt pushed: PC, and SR above it (SH7604 hardware manual 4.7, table 4.11, p. 76). The CFA is R15 as it was at
     * the function's first instruction, whatever its prologue pushes after (#996) */
    const uint32_t * const pushed = (const uint32_t *)__builtin_dwarf_cfa();

    _master_oci_sr = pushed[1];

    _frt_oci_handler(_master_ihr_table);
}

uint8_t
__cpu_frt_oci_level_get(void)
{
    return (uint8_t)((_master_oci_sr & CPU_SR_I_BITS_MASK) >> 4);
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
// (#837, cpu/frt.h). The caller masks interrupts, from OCRS's select to here (#854).
static void
_ocr_write(uint16_t count)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->ocrah = (uint8_t)(count >> 8);
    cpu_ioregs->ocral = (uint8_t)(count & 0xFF);
}

static cpu_frt_ihr_t *
_ihr_table_get(void)
{
    const cpu_which_t which_cpu = cpu_dual_executor_get();

    return _ihr_tables[which_cpu];
}
