/*
 * Name:         old_cpu_frt.c
 * Description:  The control of frt_ocrs (#854): Janus's cpu_frt.c with cpu_frt_oca_set and cpu_frt_ocb_set as they
 *               were at 6365bf5c, TOCR's OCRS select and the read-modify-writes of TIER, FTCSR and TOCR made unmasked
 *               and only the two byte writes of the compare register masked (#837). The file is linked instead of
 *               the archive's, whose every function it defines.
 * Version:      0.1.0
 * Created:      17-12-2026
 * Modified:     17-12-2026
 * Author:       Sebastian Toyos
 */

/* The declarations under the old names come first, so the rename below leaves them */
#include <cpu/frt.h>

/* cpu_frt_init's clears call the fixed ones under the new names: only once, at the start */
void _cpu_frt_oca_set_fixed(uint16_t count, cpu_frt_ihr_t ihr);
void _cpu_frt_ocb_set_fixed(uint16_t count, cpu_frt_ihr_t ihr);

#define cpu_frt_oca_set _cpu_frt_oca_set_fixed
#define cpu_frt_ocb_set _cpu_frt_ocb_set_fixed
#include "libjanus/scu/bus/cpu/cpu_frt.c"
#undef cpu_frt_oca_set
#undef cpu_frt_ocb_set

/* The included file's _ocr_write leaves the mask to its caller since #854: 6365bf5c's masked its two writes itself */
static void _old_ocr_write(uint16_t count);

/* 6365bf5c's, but for _old_ocr_write's name */
void
cpu_frt_oca_set(uint16_t count, cpu_frt_ihr_t ihr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    /* Disable interrupt */
    cpu_ioregs->tier &= ~0x08;
    cpu_ioregs->ftcsr &= ~0x08;

    /* Select OCRA register and select output compare A match */
    cpu_ioregs->tocr &= ~0x12;
    _old_ocr_write(0);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    ihr_table[IHR_INDEX_OCAI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        cpu_ioregs->tocr &= ~0x10;
        _old_ocr_write(count);

        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        /* Compare on match A */
        cpu_ioregs->tocr |= 0x02;
        cpu_ioregs->tier |= 0x08;
    }
}

/* 6365bf5c's, but for _old_ocr_write's name */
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
    _old_ocr_write(0);

    cpu_frt_ihr_t * const ihr_table = _ihr_table_get();

    ihr_table[IHR_INDEX_OCBI] = ((count > 0) && (ihr != NULL)) ? ihr : __BIOS_DEFAULT_HANDLER;
    __compiler_membar();

    if ((count > 0) && (ihr != NULL)) {
        _old_ocr_write(count);

        __cpu_intc_master_claim(CPU_INTC_INTERRUPT_FRT_OCI, _master_oci_handler);

        cpu_ioregs->tocr |= 0x01;
        cpu_ioregs->tier |= 0x04;
    }
}

/* 6365bf5c's _ocr_write */
static void
_old_ocr_write(uint16_t count)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint32_t i_bits = __cpu_frt_temp_lock();

    cpu_ioregs->ocrah = (uint8_t)(count >> 8);
    cpu_ioregs->ocral = (uint8_t)(count & 0xFF);

    __cpu_frt_temp_unlock(i_bits);
}
