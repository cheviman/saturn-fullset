/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _SCSP_INTERNAL_H_
#define _SCSP_INTERNAL_H_

#include <stdint.h>

#include <scu-internal.h>

// Sound RAM as the SH-2 reaches it, cache-through, at 0x25A00000 (SCU User's Manual, Figure 1.5, "Sound Region").
#define SOUND_RAM(x) (0x25A00000UL + (x))

extern void __scsp_init(void);

/* scsp_sound.c's, for scsp_feed.c. Queues a command's 16 words: what scsp_sound_play() and the rest return. */
extern int32_t __scsp_sound_queue(const uint16_t *words);

/* Takes bytes of sound RAM (a multiple of 4) after what is loaded: their byte address, 4-aligned, or 0 when there
 * isn't room or scsp_sound_init() wasn't called. */
extern uint32_t __scsp_sound_take(uint32_t bytes);

#endif /* !_SCSP_INTERNAL_H_ */
