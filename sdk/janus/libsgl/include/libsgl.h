/**
 *    Name:         libsgl.h
 *    Description:  libsgl's own functions, which SGL doesn't have (#364): written by hand, not by gen_interface.py
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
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
