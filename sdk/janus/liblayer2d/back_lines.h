/**
 *    Name:         back_lines.h
 *    Description:  A back colour a line (#127): a gradient from a top colour to a bottom one, for Janus's
 *                  vdp2_scrn_back_buffer_set, which turns the back screen's line mode on (BKCLMD), and
 *                  vdp2_scrn_back_sync, which sends the table. The back screen shows where no other screen does
 *                  (VDP2 User's Manual ST-058-R2, 7.2, p. 175).
 *    Version:      0.1.2
 *    Created:      23-11-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A table is one colour a line in the non-interlaced and double-density modes, and one every two lines in
 *    single-density interlace (Figure 7.4, p. 175): count is the table's, not the display's. A sky:
 *
 *        static rgb1555_t sky[224];
 *        back_gradient_fill(sky, 224, RGB1555(1, 4, 8, 31), RGB1555(1, 31, 24, 16));
 *        vdp2_scrn_back_buffer_set(VDP2_VRAM_ADDR(3, 0x1FC00), sky, 224);
 *        vdp2_scrn_back_sync();
 */

/**
 * @file
 * @brief A back colour a line (#127): a gradient from a top colour to a bottom one, for Janus's
 * vdp2_scrn_back_buffer_set, which turns the back screen's line mode on (BKCLMD), and vdp2_scrn_back_sync, which sends
 * the table. The back screen shows where no other screen does (VDP2 User's Manual ST-058-R2, 7.2, p. 175).
 */

#ifndef _LAYER2D_BACK_LINES_H_
#define _LAYER2D_BACK_LINES_H_

#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/color/rgb1555.h>

__BEGIN_DECLS

/// Fills table[0..count-1]: entry k's red, green and blue are top's plus (bottom's - top's) * k / (count - 1),
/// the division truncated toward 0, so entry 0 is top and entry count - 1 is bottom; one entry is top. The MSB
/// of each entry is set, as an RGB colour (Figure 7.5, p. 176, keeps only the 5-bit RGB).
///
/// @param table The gradient table to fill with `count` entries.
/// @param count The number of entries to fill; at least 1.
/// @param top The colour at entry 0.
/// @param bottom The colour at entry count - 1.
///
/// ### Example
/// @code{.c}
/// static rgb1555_t sky[224];
/// back_gradient_fill(sky, 224, RGB1555(1, 4, 8, 31), RGB1555(1, 31, 24, 16));
/// @endcode
void back_gradient_fill(rgb1555_t *table, uint16_t count, rgb1555_t top, rgb1555_t bottom);

__END_DECLS

#endif /* !_LAYER2D_BACK_LINES_H_ */
