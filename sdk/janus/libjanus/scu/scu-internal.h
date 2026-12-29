/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _SCU_INTERNAL_H_
#define _SCU_INTERNAL_H_

#include <stdint.h>
#include <stddef.h>

#include <scu/dma.h>
#include <scu/map.h>

extern void __scu_init(void);
extern void __scu_dma_init(void);
extern void __scu_dsp_init(void);
extern void __scu_timer_init(void);

/* An indirect transfer started on the level at once, with no end callback, from a V-blank-in handler (#1001) */
extern void __scu_dma_table_start(scu_dma_level_t level, const scu_dma_xfer_t *table, uint32_t dst_stride);

/* A transfer the SCU's DMA doesn't take (scu/dma_rules.h, #1154): stops the program as an assert does, naming func,
 * the rule, the source, the destination and the size */
extern void __noreturn __scu_dma_refused(const char *func, scu_dma_refusal_t refusal, uintptr_t dst, uintptr_t src,
    size_t len);

/* scu_dma_refusal_get() in one copy for every caller. Inlined into each of them it made DMA_ScuMemCopy's path some
 * 700 bytes longer, whose lines pushed 52 longwords of the program's data out of the cache (sgl_dma, #1154) */
extern scu_dma_refusal_t __scu_dma_refusal(uintptr_t dst, uintptr_t src, size_t len, size_t len_max);

/* scu_dma_transfer() for a transfer its caller has put to __scu_dma_refusal() */
extern void __scu_dma_transfer_checked(scu_dma_level_t level, void *dst, const void *src, size_t len);

/* Stops at the call what a level of len_max bytes doesn't take. As assert(), nothing with NDEBUG */
static inline void __always_inline
__scu_dma_check(const char *func __unused, uintptr_t dst __unused, uintptr_t src __unused, size_t len __unused,
    size_t len_max __unused)
{
#ifndef NDEBUG
    const scu_dma_refusal_t refusal = __scu_dma_refusal(dst, src, len, len_max);

    if (refusal != SCU_DMA_REFUSAL_NONE) {
        __scu_dma_refused(func, refusal, dst, src, len);
    }
#endif /* !NDEBUG */
}

#endif /* !_SCU_INTERNAL_H_ */
