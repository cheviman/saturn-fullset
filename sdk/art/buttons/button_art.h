/**
 *    Name:         button_art.h
 *    Description:  The Saturn's buttons as art (#1191), for the prompts and the controls page of a game: each picture's
 *                  number in the sheets that saturn_add_button_art() converts, the button that each one shows, where each
 *                  lit piece goes on the pad, and the sheets in other colours. Written by make_buttons.py, which draws
 *                  them: a change goes there.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.0: the 3D Control Pad, and button_art_device_get, #1216)
 *    Author:       Sebastian Toyos
 */

#ifndef BUTTON_ART_H
#define BUTTON_ART_H

#include <stddef.h>
#include <stdint.h>
#include <input.h>

/** The pictures, by their frame in a sheet of either style. The first BUTTON_ART_BUTTONS are the pad's buttons, in the
 * order of button_art_pieces too. START is also in a sheet of its own, twice as wide, for the sizes where its word doesn't
 * fit in the others' width. */
typedef enum button_art {
	/** The button A. */
	BUTTON_ART_A,
	/** The button B. */
	BUTTON_ART_B,
	/** The button C. */
	BUTTON_ART_C,
	/** The button X. */
	BUTTON_ART_X,
	/** The button Y. */
	BUTTON_ART_Y,
	/** The button Z. */
	BUTTON_ART_Z,
	/** START. */
	BUTTON_ART_START,
	/** The cross's up, as a button. */
	BUTTON_ART_UP,
	/** The cross's right, as a button. */
	BUTTON_ART_RIGHT,
	/** The cross's down, as a button. */
	BUTTON_ART_DOWN,
	/** The cross's left, as a button. */
	BUTTON_ART_LEFT,
	/** The pad's left shoulder button. */
	BUTTON_ART_L,
	/** The pad's right shoulder button. */
	BUTTON_ART_R,
	/** The 3D Control Pad's left trigger. */
	BUTTON_ART_TRIGGER_L,
	/** The 3D Control Pad's right trigger. */
	BUTTON_ART_TRIGGER_R,
	/** The cross, with nothing pressed. */
	BUTTON_ART_DPAD,
	/** The cross, with up pressed. */
	BUTTON_ART_DPAD_UP,
	/** The cross, with right pressed. */
	BUTTON_ART_DPAD_RIGHT,
	/** The cross, with down pressed. */
	BUTTON_ART_DPAD_DOWN,
	/** The cross, with left pressed. */
	BUTTON_ART_DPAD_LEFT,
	/** The cross, left and right. */
	BUTTON_ART_DPAD_HORIZONTAL,
	/** The cross, up and down. */
	BUTTON_ART_DPAD_VERTICAL,
	/** The 3D Control Pad's stick, let go. */
	BUTTON_ART_STICK,
	/** The stick, pushed up. */
	BUTTON_ART_STICK_UP,
	/** The stick, pushed right. */
	BUTTON_ART_STICK_RIGHT,
	/** The stick, pushed down. */
	BUTTON_ART_STICK_DOWN,
	/** The stick, pushed left. */
	BUTTON_ART_STICK_LEFT,
	/** The mouse, with nothing pressed. */
	BUTTON_ART_MOUSE,
	/** The mouse's left button. */
	BUTTON_ART_MOUSE_LEFT,
	/** The mouse's middle button. */
	BUTTON_ART_MOUSE_MIDDLE,
	/** The mouse's right button. */
	BUTTON_ART_MOUSE_RIGHT,
	/** The mouse, moved. */
	BUTTON_ART_MOUSE_MOVE,
	/** The whole pad, small. */
	BUTTON_ART_PAD,
	/** The whole 3D Control Pad, small. */
	BUTTON_ART_PAD_3D,
	/** How many pictures there are. */
	BUTTON_ART_COUNT
} button_art_t;

/** The pad's buttons: the first pictures, and the pieces that light on the pad. */
#define BUTTON_ART_BUTTONS 13

/** The bits of input_device_t's held and pressed that each picture shows, by button_art_t: any of them. 0 for the ones that
 * no button is, the stick's and the mouse's movement among them. */
static const uint32_t button_art_inputs[BUTTON_ART_COUNT] = {
	/* a */ INPUT_A,
	/* b */ INPUT_B,
	/* c */ INPUT_C,
	/* x */ INPUT_X,
	/* y */ INPUT_Y,
	/* z */ INPUT_Z,
	/* start */ INPUT_START,
	/* up */ INPUT_UP,
	/* right */ INPUT_RIGHT,
	/* down */ INPUT_DOWN,
	/* left */ INPUT_LEFT,
	/* l */ INPUT_L,
	/* r */ INPUT_R,
	/* trigger_l */ INPUT_L,
	/* trigger_r */ INPUT_R,
	/* dpad */ INPUT_UP | INPUT_RIGHT | INPUT_DOWN | INPUT_LEFT,
	/* dpad_up */ INPUT_UP,
	/* dpad_right */ INPUT_RIGHT,
	/* dpad_down */ INPUT_DOWN,
	/* dpad_left */ INPUT_LEFT,
	/* dpad_horizontal */ INPUT_LEFT | INPUT_RIGHT,
	/* dpad_vertical */ INPUT_UP | INPUT_DOWN,
	/* stick */ 0,
	/* stick_up */ 0,
	/* stick_right */ 0,
	/* stick_down */ 0,
	/* stick_left */ 0,
	/* mouse */ 0,
	/* mouse_left */ INPUT_MOUSE_LEFT,
	/* mouse_middle */ INPUT_MOUSE_MIDDLE,
	/* mouse_right */ INPUT_MOUSE_RIGHT,
	/* mouse_move */ 0,
	/* pad */ 0,
	/* pad_3d */ 0,
};

/** A piece of the pad when it is lit: its picture, and its place over button_art_pad, from the corner of each. */
typedef struct button_art_piece {
	/** 1 for a frame of button_art_pad_shoulders, 0 for one of button_art_pad_keys. */
	uint8_t shoulder;
	/** The frame of its sheet. */
	uint8_t frame;
	/** How far to the right of the pad's corner it goes, in dots. */
	uint8_t x;
	/** How far under it, in dots. */
	uint8_t y;
} button_art_piece_t;

/** The pad's lit pieces, by button_art_t's first BUTTON_ART_BUTTONS. */
static const button_art_piece_t button_art_pieces[BUTTON_ART_BUTTONS] = {
	/* a */ { 0, 0, 171, 106 },
	/* b */ { 0, 1, 196, 90 },
	/* c */ { 0, 2, 224, 80 },
	/* x */ { 0, 3, 162, 78 },
	/* y */ { 0, 4, 183, 65 },
	/* z */ { 0, 5, 205, 58 },
	/* start */ { 0, 6, 124, 103 },
	/* up */ { 0, 7, 55, 71 },
	/* right */ { 0, 8, 69, 84 },
	/* down */ { 0, 9, 55, 97 },
	/* left */ { 0, 10, 41, 84 },
	/* l */ { 1, 0, 36, 14 },
	/* r */ { 1, 1, 164, 14 },
};

/** How many colours a sheet's palette has. */
#define BUTTON_ART_COLORS 16
/** The level of a sheet's ink, of the 5 bits that a channel has. */
#define BUTTON_ART_INK 2
/** The level of its white. */
#define BUTTON_ART_WHITE 31
/** A channel's bits in a colour. */
#define BUTTON_ART_CHANNEL_BITS 5
/** A channel's largest level, which is its mask too. */
#define BUTTON_ART_CHANNEL_MAX ((1 << BUTTON_ART_CHANNEL_BITS) - 1)
/** Red, green and blue. */
#define BUTTON_ART_CHANNELS 3
/** The bit that says that a word is a colour, and not a number of one (VDP1 User's Manual ST-013-R3, 6.3, p. 91). */
#define BUTTON_ART_RGB 0x8000
/** A colour of a sheet's palette, each channel from 0 to 31. */
#define BUTTON_ART_COLOR(red, green, blue) ((uint16_t)(BUTTON_ART_RGB | ((blue) << (2 * BUTTON_ART_CHANNEL_BITS)) | \
    ((green) << BUTTON_ART_CHANNEL_BITS) | (red)))

/**
 * Writes a sheet's palette in other colours, for a button that is lit, off, or of its own colour: the sheets are greys, and
 * each one becomes as much of the light colour as it is white. The clear colour stays clear.
 *
 * @code
 * uint16_t red[BUTTON_ART_COLORS];
 * button_art_colors_set(red, button_art_fill_palette, BUTTON_ART_COLOR(0, 0, 0), BUTTON_ART_COLOR(31, 6, 6));
 * @endcode
 *
 * @param to      The palette to write, BUTTON_ART_COLORS words.
 * @param palette A sheet's own: button_art_fill_palette, button_art_pad_palette and the rest.
 * @param dark    What the ink becomes, a BUTTON_ART_COLOR().
 * @param light   What the white becomes, another.
 */
static inline void
button_art_colors_set(uint16_t *to, const uint16_t *palette, uint16_t dark, uint16_t light)
{
	for (int i = 0; i < BUTTON_ART_COLORS; i++) {
		/* The three channels of a grey are the same, so red is its level. */
		const int level = (palette[i] & BUTTON_ART_CHANNEL_MAX) - BUTTON_ART_INK;
		int color = BUTTON_ART_RGB;

		for (int channel = 0; channel < BUTTON_ART_CHANNELS; channel++) {
			const int shift = channel * BUTTON_ART_CHANNEL_BITS;
			const int from = (dark >> shift) & BUTTON_ART_CHANNEL_MAX;
			const int into = (light >> shift) & BUTTON_ART_CHANNEL_MAX;

			color |= (from + (((into - from) * level) / (BUTTON_ART_WHITE - BUTTON_ART_INK))) << shift;
		}
		to[i] = (palette[i] == 0) ? 0 : (uint16_t)color;
	}
}

/**
 * The picture of what is plugged in, to say which controller a player has, or to let them pick one.
 *
 * The 3D Control Pad with its switch in digital mode reports what the pad does (ID 02H, read on a console, #747), so then
 * it is the pad's: its own is for the analog mode.
 *
 * @code
 * const button_art_t picture = button_art_device_get(input_get(0));
 *
 * if (picture != BUTTON_ART_COUNT) {
 *         drawSpriteFrame(prompts, picture, 100, 180, FLIP_NONE);
 * }
 * @endcode
 *
 * @param device One of input_get()'s, or NULL.
 * @return BUTTON_ART_PAD, BUTTON_ART_PAD_3D or BUTTON_ART_MOUSE; BUTTON_ART_COUNT for nothing, and for a device that has no
 *         picture here: the Mission Stick, the wheel, the gun, the keyboard and the Mega Drive's pads.
 */
static inline button_art_t
button_art_device_get(const input_device_t *device)
{
	if (device == NULL) {
		return BUTTON_ART_COUNT;
	}
	switch (device->kind) {
	case INPUT_KIND_PAD:
		return BUTTON_ART_PAD;
	case INPUT_KIND_ANALOG:
		/* The Mission Stick is of this kind too. */
		return (device->id == ID_ANALOG) ? BUTTON_ART_PAD_3D : BUTTON_ART_COUNT;
	case INPUT_KIND_MOUSE:
		return BUTTON_ART_MOUSE;
	default:
		return BUTTON_ART_COUNT;
	}
}

#endif
