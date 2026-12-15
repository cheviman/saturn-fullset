/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/cdefs.h>

#include <cpu/intc.h>

#include <scu/timer.h>
#include <scu/ic.h>

static void _timer_set(scu_ic_interrupt_t vector, scu_ic_mask_t mask, scu_timer_ihr_t ihr);

void
__scu_timer_init(void)
{
    scu_timer_t0_clear();
    scu_timer_t1_clear();

    scu_timer_t0_value_set(0);
    scu_timer_t1_value_set(0);

    scu_timer_disable();
}

void
scu_timer_t0_set(scu_timer_ihr_t ihr)
{
    _timer_set(SCU_IC_INTERRUPT_TIMER_0, SCU_IC_MASK_TIMER_0, ihr);
}

void
scu_timer_t1_set(scu_timer_ihr_t ihr)
{
    _timer_set(SCU_IC_INTERRUPT_TIMER_1, SCU_IC_MASK_TIMER_1, ihr);
}

static void
_timer_set(scu_ic_interrupt_t vector, scu_ic_mask_t mask, scu_timer_ihr_t ihr)
{
    scu_ic_mask_chg(SCU_IC_MASK_ALL, mask);

    /* The handler is stored while the timer is masked, and only then unmasked. Before #761 the unmask came first,
     * and a fire between the two went to the handler from before: sdk/tests/isr_race's timer disc, which calls the
     * setter at every point of a line after a fire, saw it in 9 of 512 calls for each timer on 56d0b648, and in none
     * in this order. The BIOS's call in the unmask keeps the store before it, as #741 asks */
    /* A fire while the timer is masked here is not lost: on the console the BIOS's unmask lets it be taken once
     * (sdk/tests/scu_mask_chg, 15-12-2026: scu_ic_mask_chg's doc, #780), so the unmask stays the BIOS's call. The
     * native emulator loses that fire, its SCU differing from the console's (#822). */
    scu_ic_ihr_set(vector, ihr);

    if (ihr != NULL) {
        scu_ic_mask_chg(~mask, SCU_IC_MASK_NONE);
    }
}
