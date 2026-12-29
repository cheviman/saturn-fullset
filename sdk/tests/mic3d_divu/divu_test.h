/**
 *    Name:         divu_test.h
 *    Description:  What sdk/tests/mic3d_divu's program (#1168) and its two overlays share: the overlays' entries, and the frame
 *                  each draws with its copy of libmic3d.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DIVU_TEST_H
#define DIVU_TEST_H

#include <stdbool.h>
#include <stdint.h>

#include <mic3d.h>

// DIVUA's and DIVUB's entries: a frame of their own copy of libmic3d, drawn split. Returns the slave's FRT ticks in
// it, 0 if the slave had no part.
extern uint32_t diva_draw(workarea_mic3d_t *workarea);
extern uint32_t divb_draw(workarea_mic3d_t *workarea);
// DIVUB's too: a job of the program's on the slave that raises the DIVU's interrupt level there and divides by 0.
// Returns the level the slave had before.
extern uint32_t divb_overflow(void);
// DIVUA's too: the same frame with both faces, or with each face's last two corners on the camera's plane (z of 0)
// for plane, and the DIVU's level as it is. Returns the commands the frame drew.
extern uint32_t diva_plane(workarea_mic3d_t *workarea, bool plane);
// DIVUB's too: the slave's DVCR's OVF, read by a job there.
extern uint32_t divb_slave_overflowed(void);

#endif /* DIVU_TEST_H */
