/**
 *    Name:         race_hold.h
 *    Description:  dma_race's hold (#838): included by the copies of scu_dma.c the race discs link
 *                  (race_scu_dma.c, old_scu_dma_race.c) before scu_dma.c itself. Every caller there sets a level's end
 *                  callback between its registers and its start (scu_dma_level_end_set, between scu_dma_config_set and
 *                  scu_dma_level_fast_start), so a hold in callback_set sits in the window where a V-blank-in loses
 *                  the copy: race.c asks for it once before a copy, and the hold keeps the start back over the next
 *                  V-blank-in, as it can come there by chance. dma_level_held's way (gst_held.c), one level down.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DMA_LIST_RACE_HOLD_H
#define DMA_LIST_RACE_HOLD_H

#include <stdbool.h>

/* The declaration comes first, so the macro below changes only the calls after it */
#include <sys/callback-list.h>

/* Set by race.c before a copy; the hold clears it, so it holds once: not the V-blank-in's own calls */
extern volatile bool race_hold_once;

/* From the next V-BLANK-OUT through V-BLANK-IN to the V-BLANK-OUT after it, by TVSTAT, so the V-blank-in comes
 * while it waits unless interrupts are masked */
extern void race_hold(void);

#define callback_set(callback, handler, work) (callback_set((callback), (handler), (work)), race_hold())

#endif /* !DMA_LIST_RACE_HOLD_H */
