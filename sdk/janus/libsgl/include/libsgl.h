/**
 *    Name:         libsgl.h
 *    Description:  libsgl's own functions, which SGL doesn't have (#364): written by hand, not by gen_interface.py
 *    Version:      0.1.1
 *    Created:      05-12-2026
 *    Modified:     05-12-2026 (0.1.1: what the drawing calls wait for, #18)
 *    Author:       Sebastian Toyos
 *
 *    What libsgl's drawing calls wait for (#18). The first drawing call of a frame (slPutPolygon, slPutPolygonS,
 *    slPutPolygonX, slDispPolygon, the sprite calls, slSetSprite and slWindow) waits until the frame before has
 *    gone to VDP1 VRAM, which libsgl does in the V-blank-out after slSynch (list.c, _sgl_list_open). It never gives
 *    up waiting: a drawing call made where the V-blank-out can't be taken waits forever. That is from a V-blank-in
 *    or V-blank-out handler, from any handler at a priority level at or above
 *    the V-blank-out's, or with the SR's interrupt mask there, whenever slSynch has closed a frame that hasn't gone
 *    out yet (slSynch returned at once, SynchCount below 0, or the call comes between slSynch and the V-blank-out).
 *    //? Whether SGL waits there too, and for how long, isn't in spec/: libsgl doesn't refuse the call, it waits.
 */

#ifndef LIBSGL_H
#define LIBSGL_H

#ifdef __cplusplus
extern "C" {
#endif

/* Janus's crash screen for the master's CPU exceptions (vectors 4 to 12) instead of the BIOS's handlers. A program on
 * SGL keeps the BIOS's there (spec/sgl/system.md, "The exception vectors"), and so does libsgl unless the program
 * calls this, before slInitSystem or after it. It also arms Janus's stack guard, which breaks to vector 12
 * (docs/decisions.md, #364). */
void sgl_crash_screen_set(void);

#ifdef __cplusplus
}
#endif

#endif /* !LIBSGL_H */
