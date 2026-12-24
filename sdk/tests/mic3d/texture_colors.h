/**
 *    Name:         texture_colors.h
 *    Description:  What texture_colors.c and texture_colors.py share (#704): where each of the models goes, on the screen
 *                  and in VDP1 VRAM and colour RAM, and the record the disc leaves
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef TEXTURE_COLORS_H
#define TEXTURE_COLORS_H

// The same model in four colour modes: RGB, 16 colours, 256 colours, and one of 16 whose windows are of 256.
#define COLORS_MODELS 4

// The orthographic camera at the scale whose unit is one dot (render_orthographic_set: W^2 / (H s) dots a unit, W 320 and
// H 224), so models a whole number of units apart are drawn the same dot for dot.
#define COLORS_SCREEN_WIDTH 320
#define COLORS_SCREEN_HEIGHT 224
// The models' middles, from the screen's, and the box of dots round each that holds it.
#define COLORS_FIRST_X -114
#define COLORS_STRIDE_X 76
#define COLORS_BOX_WIDTH 76
#define COLORS_BOX_TOP 60
#define COLORS_BOX_HEIGHT 104

// Each model's characters, from here on, and its colour bank's CMDCOLR: 256 entries of colour RAM each.
#define COLORS_VRAM 0x20000
#define COLORS_VRAM_STRIDE 0x4000
#define COLORS_BANK_STRIDE 0x100

// The record, in VDP2 VRAM's bank A0, 32-bit words: COLORS_DONE, then for each model the bytes of its characters and the
// master's FRT counts the VDP1 took to draw it alone, the least and the most of COLORS_TIMES.
#define COLORS_RECORD_OFFSET 0x0
#define COLORS_ROW_WORDS 3
#define COLORS_TIMES 16
#define COLORS_DONE 0x434F4C52UL

#endif /* !TEXTURE_COLORS_H */
