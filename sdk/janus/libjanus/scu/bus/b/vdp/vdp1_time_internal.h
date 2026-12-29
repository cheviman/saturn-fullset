/**
 *    Name:         vdp1_time_internal.h
 *    Description:  What vdp1_time.c shares with vdp_sync.c and with libmeter (#1178). Not installed.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_VDP1_TIME_INTERNAL_H_
#define _JANUS_VDP1_TIME_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <scu/ic.h>

__BEGIN_DECLS

// vdp_sync.c's. A program that doesn't call them links none of them.

// Puts hook where the fixed and variable modes write PTMR for a list, and returns what was there.
void (*__vdp1_sync_plot_hook_set(void (*hook)(void)))(void);
// Whether a list was started and the frame buffers haven't changed since.
bool __vdp1_sync_list_started(void);
// Whether the sprite draw end's vector has Janus's own handler, which vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)
// puts over the one that was there, and handler is the one it calls.
bool __vdp1_sprite_end_calls(scu_ic_ihr_t handler);

// vdp1_time.c's, for libmeter.

// Whether a drawing is still going at the count now, and for how many ticks.
bool __vdp1_sync_time_drawing_at(uint32_t now, uint32_t *ticks);
// A handler over vdp1_time.c's returned at the count at: an end that waited for it is at most.
void __vdp1_sync_time_handler_exit(uint32_t at);
// cpu_perf_count_get moved by so much, from a restart of the counts (cpu_perf_init): the counts kept move with it.
// Called with interrupts masked.
void __vdp1_sync_time_count_moved(uint32_t moved);

__END_DECLS

#endif /* !_JANUS_VDP1_TIME_INTERNAL_H_ */
