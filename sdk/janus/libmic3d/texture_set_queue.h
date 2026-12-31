/**
 *    Name:         texture_set_queue.h
 *    Description:  What a texture set asks of Janus's DMA queue (#1264): whether a load it made is in VDP1 VRAM yet or
 *                  waits for a VBLANK-IN. Apart from texture_set.c so that the PC builds the set with a queue of its own
 *                  (sdk/tests/texture_set); texture_need.c has the Saturn's.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_TEXTURE_SET_QUEUE_H_
#define _MIC3D_TEXTURE_SET_QUEUE_H_

#include <stdbool.h>
#include <stdint.h>

/// The queue as it was before a load.
typedef struct texture_set_queue_mark {
	/// The times it had been sent.
	uint32_t sent;
	/// The transfers it held.
	uint32_t count;
} texture_set_queue_mark_t;

/// Before a load.
texture_set_queue_mark_t __texture_set_queue_mark(void);

/// After it: 0 when its dots are in VRAM, and otherwise what __texture_set_queue_sent() takes.
uint32_t __texture_set_queue_ticket(texture_set_queue_mark_t mark);

/// Whether the load that got the ticket is in VRAM.
bool __texture_set_queue_sent(uint32_t ticket);

#endif /* !_MIC3D_TEXTURE_SET_QUEUE_H_ */
