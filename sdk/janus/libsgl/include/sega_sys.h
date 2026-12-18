/**
 *    Name:         sega_sys.h
 *    Description:  SGL's header of this name, the 3 names of it interface.json gives
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written by gen_interface.py from spec/sgl/interface.json (#18, #22): edit the generator, not
 *    this file.
 */

/**
 * @file
 * @brief SGL's header of this name, the 3 names of it interface.json gives.
 */

#ifndef _JANUS_SGL_SEGA_SYS_H_
#define _JANUS_SGL_SEGA_SYS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Checks that the disc has the CD-DA track given (spec/sgl/system.md, #561). It ends the file transfer that may be
 * going on (commands 75H and 06H) and reads the disc's table of contents (02H, then 06H). When the track is there as
 * audio it moves the pickup to its index 0 (11H, 1100 0200 0000 0000 for track 2) and returns; when it isn't, it leaves
 * for the BIOS's CD player as SYS_Exit does and doesn't return. Janus's cd_block_cdda_track_cue() and
 * cd_block_cd_player_exit(). A data track doesn't count as there, and an argument outside 1 to 99 leaves as an absent
 * track does: neither is measured.
 *
 * ### Example
 * @code{.c}
 * SYS_CheckTrack(2); // returns only when the disc has CD-DA track 2
 * @endcode
 */
extern void SYS_CheckTrack(int32_t);
/**
 * Leaves the program for the BIOS's CD player and doesn't come back (spec/sgl/system.md, #561): it writes 0BE1 to HIRQ,
 * sends 00H, 04H with its parameters at 0 and 75H, then runs the BIOS's CD player. Janus's cd_block_cd_player_exit().
 * The argument isn't passed on: what it means to the BIOS isn't measured, and 0 and 1 end in the same picture.
 *
 * ### Example
 * @code{.c}
 * SYS_Exit(0); // to the BIOS's CD player; doesn't come back
 * @endcode
 */
extern void SYS_Exit(int32_t);

#ifdef __cplusplus
}
#endif

#include "sega_sys_macros.h"

#endif /* _JANUS_SGL_SEGA_SYS_H_ */
