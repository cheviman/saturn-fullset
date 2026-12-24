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

#endif /* !_SCU_INTERNAL_H_ */
