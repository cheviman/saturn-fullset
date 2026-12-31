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

/* scsp_feed.c's, for qoa_pool.c too: count 8-bit samples into sound RAM from a byte address, by words and longwords.
 * What is before the first in its word stays, and what is after the last in its word becomes silence. */
extern void __scsp_sound_copy8(uint32_t address, const uint8_t *samples, uint32_t count);

/* The scsp_sound_init() calls until now: sound RAM taken under another count isn't its taker's any more. */
extern uint32_t __scsp_sound_starts(void);

/* The sounds a slot was given to until now, modulo 65536: a play, a stream, a feed's opening or a song. Under another count
 * than its feed's opening left, the slot is another sound's. */
extern uint16_t __scsp_sound_takes(uint8_t slot);

/* The pitch's ranges, OCT 4 bits in two's complement and FNS 10 (ST-077-R2 p. 73-74), and DIPAN's (p. 86, Table 4.28). */
#define SCSP_SOUND_OCT_MIN	(-8)
#define SCSP_SOUND_OCT_MAX	7
#define SCSP_SOUND_FNS_MAX	1023
#define SCSP_SOUND_PAN_MAX	31

#endif /* !_SCSP_INTERNAL_H_ */
