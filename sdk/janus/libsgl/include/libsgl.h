/**
 *    Name:         libsgl.h
 *    Description:  libsgl's own functions, which SGL doesn't have (#364): written by hand, not by gen_interface.py
 *    Version:      0.1.2
 *    Created:      05-12-2026
 *    Modified:     05-12-2026 (0.1.1: what the drawing calls wait for, #18)
 *                  07-12-2026 (0.1.2: they wait for nothing, SpriteBuf's halves, #509)
 *    Author:       Sebastian Toyos
 *
 *    What libsgl's drawing calls wait for (#18, #509): nothing. A frame builds its commands in the half of SpriteBuf
 *    the one before didn't use (spec/sgl/sprite.md, "Where a command is built"), so a frame that slSynch closed can
 *    go to VDP1 VRAM at the next V-blank-out while the next one is made. Only slSynch waits, before it writes
 *    SortList again, for the transfer that the V-blank-out started from it to end (list.c, _sgl_list_close).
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
