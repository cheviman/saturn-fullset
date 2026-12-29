/**
 *    Name:         split.h
 *    Description:  A screen split at a line (#1097): the VDP2's registers have other values from a line of the picture
 *                  down, as part of the frame that vdp2_sync() shows. Water that changes the colours, a status bar with
 *                  its own scroll.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The registers are set with the calls that set them for a whole frame, between vdp2_split_begin() and
 *    vdp2_split_end():
 *
 *        while (true) {
 *            vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, back_x);
 *            vdp2_split_begin(water_line);
 *            vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(512));
 *            vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, back_x + wave);
 *            vdp2_split_end();
 *            vdp2_sync();
 *            vdp2_sync_wait();
 *        }
 */

#ifndef _JANUS_VDP2_SPLIT_H_
#define _JANUS_VDP2_SPLIT_H_

/// @file
/// @brief A screen split at a line (#1097): the VDP2's registers have other values from a line of the picture down, as
/// part of the frame that vdp2_sync() shows.

#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @addtogroup VDP2_SPLIT
/// @defgroup VDP2_SPLIT VDP2 Split screen
/// Registers with other values from a line of the picture down.
/// @{

/// @brief The most splits a frame has.
#define VDP2_SPLITS_MAX 4

/// @brief The most registers a frame's splits change, each split's counted apart. A register is a word of the VDP2's
/// map: a colour RAM offset is one, a scroll is one (two with a fraction).
#define VDP2_SPLIT_REGS_MAX 32

/// @brief Starts a split: the VDP2 calls from here to @ref vdp2_split_end are for @p line and the lines under it.
///
/// @details The split belongs to the frame that is being made: it shows with the registers the next vdp2_sync()
/// commits (with VDP1_SYNC_CHANGE_TOGETHER, in the V blank that applies them, #1147), in every field that picture stays,
/// and a frame that asks for none has none. The calls between the two
/// change Janus's copy of the registers, and vdp2_split_end() puts the copy back, so what is set after it is for the
/// whole picture again.
///
/// Set the frame's registers first and its splits after: a split keeps the registers that its calls gave another value
/// than the one above the line. A frame has up to @ref VDP2_SPLITS_MAX splits, given from the top down, and each starts
/// from the one before it.
///
/// What a split can change is what is in a register: the colour RAM offsets (vdp2_cram_offset_set), the colour offset
/// (vdp2_scrn_coff_set and the others), the screens shown (vdp2_scrn_display_set), their scroll
/// (vdp2_scrn_scroll_x_set...), their priority. What is in VRAM or in colour RAM is the same for the whole picture, and
/// so are plane_scroll_set()'s map cells: under the line, scroll with vdp2_scrn_scroll_x_set().
///
/// The registers are written in the horizontal blank before the line by an interrupt of the SCU's timer 0, which is
/// Janus's from the first split on: a program with splits doesn't use scu_timer_t0_set(). Interrupts held for longer
/// than that blank (cpu_intc_mask_set) make the split land lower in that field.
/// //? Which registers a console takes at once, and which at the start of the next line, isn't measured (ST-058-R2 doesn't
/// //? say it for each one), nor how many dots after the blank starts the last one is written (#1097).
///
/// @param line The first line with the new values, from 0. 0 is the whole picture. A line past the picture is no split.
///             In double-density interlace, where a field shows every other line, an odd line is taken as the one above.
///
/// ### Example
/// @code{.c}
/// // Under line 160 the screens take their colours from 512 entries further on, and NBG1 moves 4 dots
/// vdp2_split_begin(160);
/// vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(512));
/// vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, FIX16(4));
/// vdp2_split_end();
/// vdp2_sync();
/// vdp2_sync_wait();
/// @endcode
extern void vdp2_split_begin(uint16_t line);

/// @brief Ends the split that @ref vdp2_split_begin started: the registers' copy is again the one of the lines above.
/// @details Stops with an assert when the frame's splits change more than @ref VDP2_SPLIT_REGS_MAX registers.
///
/// ### Example
/// @code{.c}
/// // A bar from line 200 down, with NBG0 alone and still
/// vdp2_split_begin(200);
/// vdp2_scrn_display_set(VDP2_SCRN_DISP_NBG0);
/// vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, FIX16(0));
/// vdp2_split_end();
/// @endcode
extern void vdp2_split_end(void);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_SPLIT_H_ */
