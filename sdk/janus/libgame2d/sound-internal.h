/**
 *    Name:         sound-internal.h
 *    Description:  What the sounds and the music share (#46): the driver's start, the slots the music leaves and the
 *                  commands' queue, and the release a taken slot waits for. Not installed.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     30-12-2026 (0.2.0: __game2d_sound_release_start() and _over(), #1243)
 *    Author:       Sebastian Toyos
 */

#ifndef _GAME2D_SOUND_INTERNAL_H_
#define _GAME2D_SOUND_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

// The sounds play on slots 0 up to this one, and the music on the ones from it to the last.
extern uint8_t __game2d_sound_slots;

// Loads and starts the 68000's driver the first time (scsp_sound_init).
extern void __game2d_sound_start(void);

// A sound plays on the slot.
extern bool __game2d_sound_voice_busy(unsigned int slot);

// For a scsp_sound_* result: with the driver's queue full, waits until the driver empties it and returns true, so
// the command is sent again and none is lost.
extern bool __game2d_sound_queue_wait(int32_t result);

// A slot was keyed off now: what __game2d_sound_release_over() is given back.
extern uint16_t __game2d_sound_release_start(void);

// Whether a slot keyed off at since has released, by the master's timer. False when it can't tell, never true early.
extern bool __game2d_sound_release_over(uint16_t since);

#endif /* !_GAME2D_SOUND_INTERNAL_H_ */
