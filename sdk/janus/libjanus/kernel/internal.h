/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _KERNEL_INTERNAL_H_
#define _KERNEL_INTERNAL_H_

#include <stdint.h>

#include <sys/cdefs.h>

#include <mm/tlsf.h>

struct state {
    uint8_t which;

    /* Both master and slave contain their own set of handles */
    tlsf_t *tlsf_handles;
};

static inline struct state * __always_inline
master_state(void)
{
    extern struct state __master_state;

    return &__master_state;
}

static inline struct state * __always_inline
slave_state(void)
{
    extern struct state __slave_state;

    return &__slave_state;
}

extern void *__end;

typedef void *(*malloc_func_t)(size_t n);
typedef void *(*memalign_func_t)(size_t align, size_t n);
typedef void (*free_func_t)(void *p);

void __reset(void);
/* What moves, still, for something that takes the machine as it is and doesn't go back (__reset, notice_halt, #1204):
 * this CPU's interrupts masked, the SCU's DMA and DSP stopped with what was going on ended, this CPU's DMA stopped and
 * the slave SH-2 off. From anywhere, an interrupt's handler included. */
void __machine_still(void);
/* The sound CPU off and the SCSP mute. After __machine_still */
void __machine_sound_still(void);

void __mm_init(void);
/* __mm_init with the heap ending at end, not at the end of high work RAM (sys_start.heap_end, sys/init.h, #583;
 * libsgl's start's, #269): __mm_init itself keeps its constant end, so Janus's own programs keep their code */
void __mm_init_heap_end(void *end);

#endif /* !_KERNEL_INTERNAL_H_ */
