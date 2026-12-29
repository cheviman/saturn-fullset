/**
 *    Name:         loading.h
 *    Description:  A loading screen that moves by itself (#914): pieces of the picture already on the screen (a
 *                  scroll plane, a palette range, a screen that blinks, words of VRAM) animated from the V-blank-in
 *                  while the program waits on the drive, and the screen given back as it was; and a colour offset
 *                  that fades it in and out meanwhile (#1187).
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.2.0: LOADING_FADE, loading_fade_to and loading_fade_done, #1187)
 *    Author:       Sebastian Toyos
 *
 *    The program draws its loading screen as any other, waits until it shows, and starts the pieces before a load:
 *
 *        static loading_piece_t pieces[] = {
 *            LOADING_SCROLL(VDP2_SCRN_NBG0, 1, FIX16(1.0f), FIX16(0.5f)),
 *            LOADING_COLOURS(VDP2_CRAM_ADDR(16), 15, 4),
 *            LOADING_BLINK(VDP2_SCRN_NBG1, 30)
 *        };
 *
 *        loading_start(pieces, 3);
 *        fs_load("LEVEL1.BIN", level, sizeof(level), NULL);      // seconds: the screen moves
 *        loading_stop();                                         // and is as it was
 *
 *    A fade (#1187) is a piece too: a colour offset that goes from one value to another, one step a field, and stays
 *    there. fade.h's can't go on in a load, because its steps are the program's calls. The program chooses the screens
 *    the offset is added to, has the picture at the fade's first value before it starts, and asks for the next fade
 *    between two reads or whenever it has the CPU:
 *
 *        static loading_piece_t pieces[] = {
 *            LOADING_FADE(VDP2_SCRN_COFF_A, FADE_TO_WHITE, 0, 16)     // out of white (fade.h's values)
 *        };
 *        const vdp2_scrn_coff_rgb_t white = { FADE_TO_WHITE, FADE_TO_WHITE, FADE_TO_WHITE };
 *
 *        vdp2_scrn_coff_set(VDP2_SCRN_NBG0, VDP2_SCRN_COFF_A);
 *        vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &white);
 *        vdp2_sync();
 *        vdp2_sync_wait();                                            // the screen is white
 *
 *        loading_start(pieces, 1);
 *        fs_load("LEVEL1.BIN", level, sizeof(level), NULL);           // fades in while it reads
 *        loading_fade_to(&pieces[0], FADE_TO_BLACK, 16);              // from where it is
 *        fs_load("MUSIC1.BIN", music, sizeof(music), NULL);           // fades out while it reads
 *        while (!loading_fade_done(&pieces[0])) {                     // a read shorter than the fade
 *        }
 *        loading_stop();                                              // and stays black
 *
 *    What moves it: Janus's V-blank-in handler calls it after its own work and the VDP2 registers' commit, in every
 *    field, whatever the program is doing: a blocking read masks interrupts only while a CD block command runs
 *    (#910). It takes no callback of the program's (vdp_sync_vblank_in_set and _after_set stay free), and a program
 *    that doesn't use it doesn't link it.
 *
 *    What it touches, and what the program leaves alone from loading_start to loading_stop:
 *    - LOADING_SCROLL: the screen's scroll registers. LOADING_BLINK: BGON for a scroll or rotation screen, the four
 *      sprite priority registers for VDP2_SCRN_SPRITE. They are written to the VDP2 itself: Janus's shadow, what
 *      vdp2_sync commits, stays the program's. Each field starts from what the shadow holds, so a commit in the
 *      middle of a load goes through, the pieces' registers over it in the same V blank; a value the program puts
 *      in the shadow for a piece's screen moves it at once, before its vdp2_sync.
 *    - LOADING_COLOURS: its colours of colour RAM. LOADING_WORDS: its words of VRAM, VDP1's or VDP2's. The program
 *      doesn't write them meanwhile: loading_stop would take them back.
 *    - LOADING_FADE: the three registers of its colour offset, COAR, COAG and COAB for A (180114H to 180118H) or
 *      COBR, COBG and COBB for B (18011AH to 18011EH), each 9 bits, signed (ST-058-R2 13.1, Color Offset Register,
 *      p. 253). It writes them to the VDP2 and to Janus's shadow alike, so a vdp2_sync in the load or after it puts
 *      the same value, and the offset stays after loading_stop. The program doesn't set that offset meanwhile. Which
 *      screens take it, CLOFEN and CLOFSL (pp. 251-252), stays the program's: vdp2_scrn_coff_set.
 *    - The pieces themselves: read and written in the interrupt. They stay in memory until loading_stop, out of
 *      what the load writes, and so does each LOADING_WORDS's memory.
 *    - Nothing else: no VDP1 list, no DMA, no memory of its own but the pieces.
 *
 *    What it can't do: the VDP1's picture stays as the frame buffer holds it. Its sprites can blink all at once
 *    (VDP2_SCRN_SPRITE), and those with palette dots have their colours cycled; a LOADING_WORDS on a command table
 *    or a texture shows only where the VDP1 draws the list again by itself every field, the 1-cycle mode (Janus's
 *    vdp1_sync_interval_set(0), libgame2d's FRAME_SYNC_FIELD). And an interrupt mask of 15 stops it.
 *
 *    Its time comes out of the V blank, and what doesn't fit goes on over the picture's first lines: LOADING_COLOURS
 *    moves each of its colours once a step, LOADING_WORDS writes each of its words, LOADING_FADE six words.
 */

/**
 * @file
 * @brief A loading screen that moves by itself (#914): pieces of the picture already on the screen (a scroll plane, a
 * palette range, a screen that blinks, words of VRAM) animated from the V-blank-in while the program waits on the
 * drive, and the screen given back as it was; and a colour offset that fades it (#1187). loading_start before the
 * load, loading_stop after it.
 */

#ifndef _LAYER2D_LOADING_H_
#define _LAYER2D_LOADING_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/fix16.h>
#include <vdp2/cram.h>
#include <vdp2/scrn.h>

__BEGIN_DECLS

/// What a piece does (loading_piece_t).
typedef enum loading_kind {
	/// A scroll screen moves.
	LOADING_KIND_SCROLL,
	/// A range of colour RAM turns: each colour takes the next one's place.
	LOADING_KIND_COLOURS,
	/// A screen is hidden and shown.
	LOADING_KIND_BLINK,
	/// Words of VRAM take each frame's values in turn.
	LOADING_KIND_WORDS,
	/// A colour offset goes from one value to another and stays there.
	LOADING_KIND_FADE
} loading_kind_t;

/// A piece of the loading screen. LOADING_SCROLL, LOADING_COLOURS, LOADING_BLINK, LOADING_WORDS and LOADING_FADE fill
/// one.
typedef struct loading_piece {
	/** What it does, which says the member of the union it takes. */
	loading_kind_t kind;
	/** The fields each step lasts, at least 1: 1 moves it 60 times a second on NTSC, 50 on PAL. A fade's is 1. */
	uint16_t fields;
	/// The fields left to the next step, and the steps taken. loading_start's: the program doesn't write them.
	uint16_t fields_left;
	/** The place in the cycle: the colours turned, the frame shown, whether it is hidden, or a fade's steps taken. */
	uint16_t step;
	/** What the piece is, by its kind. */
	union {
		struct {
			/** VDP2_SCRN_NBG0 to VDP2_SCRN_NBG3. NBG2 and NBG3 move by whole dots (SCXN2, ST-058-R2 p. 123). */
			vdp2_scrn_t screen;
			/** The dots a step moves it, as vdp2_scrn_scroll_x_set's and _y_set's: x to the left, y up. */
			fix16_t x;
			/** The dots down the plane a step adds. */
			fix16_t y;
			/** What the steps so far add. */
			fix16_t at_x;
			/** And vertically. */
			fix16_t at_y;
		} scroll; /**< LOADING_KIND_SCROLL's. */
		struct {
			/** The first colour's address (VDP2_CRAM_ADDR in modes 0 and 1), a multiple of its size. */
			vdp2_cram_t first;
			/** How many: 2 to LOADING_COLOURS_MAX. */
			uint16_t count;
		} colours; /**< LOADING_KIND_COLOURS's. */
		struct {
			/** The screens hidden together: VDP2_SCRN_NBG0 to NBG3, VDP2_SCRN_RBG0 and VDP2_SCRN_SPRITE, or'ed. */
			uint16_t screens;
		} blink; /**< LOADING_KIND_BLINK's. */
		struct {
			/** The first word's address in VDP1's VRAM or VDP2's (VDP2_VRAM_ADDR), even: a pattern name, a CMDSRCA. */
			uintptr_t address;
			/** words * frames words, a frame after another. */
			const uint16_t *values;
			/** words words of the program's, for what VRAM held: loading_start fills it, loading_stop puts it back. */
			uint16_t *saved;
			/** How many words in a row, 1 to LOADING_WORDS_MAX. */
			uint16_t words;
			/** How many frames, at least 1. */
			uint16_t frames;
		} words; /**< LOADING_KIND_WORDS's. */
		struct {
			/** The colour offset moved, VDP2_SCRN_COFF_A or _B. */
			vdp2_scrn_coff_t select;
			/** The offset loading_start begins with, on red, green and blue alike: -256 to 255 (p. 253). */
			int16_t from;
			/** The one it ends with. */
			int16_t to;
			/** The fields from one to the other, at least 1. */
			uint16_t steps;
			/// The fade going, from at_from to at_to in at_steps fields, and the offset written last. loading_start's
			/// and loading_fade_to's: the program doesn't write them.
			int16_t at_from;
			/** Where it ends. */
			int16_t at_to;
			/** Its fields. */
			uint16_t at_steps;
			/** The offset now. */
			int16_t at;
		} fade; /**< LOADING_KIND_FADE's. */
	};
} loading_piece_t;

/// The most colours a piece turns: a palette of 256 colours.
#define LOADING_COLOURS_MAX	256
/// The most words a piece writes a step: two rows of a plane's 64 cells.
#define LOADING_WORDS_MAX	128

/// A loading_piece_t: screen moves dx, dy dots (fix16_t) every step_fields fields.
#define LOADING_SCROLL(scroll_screen, step_fields, dx, dy)                                                 \
	{ .kind = LOADING_KIND_SCROLL, .fields = (step_fields),                                            \
	  .scroll = { .screen = (scroll_screen), .x = (dx), .y = (dy) } }

/// A loading_piece_t: the colour_count colours from address on turn one place every step_fields fields.
#define LOADING_COLOURS(address, colour_count, step_fields)                                                \
	{ .kind = LOADING_KIND_COLOURS, .fields = (step_fields),                                           \
	  .colours = { .first = (address), .count = (colour_count) } }

/// A loading_piece_t: the screens hidden and shown, step_fields fields each.
#define LOADING_BLINK(hidden_screens, step_fields)                                                         \
	{ .kind = LOADING_KIND_BLINK, .fields = (step_fields), .blink = { .screens = (hidden_screens) } }

/// A loading_piece_t: word_count words at vram_address take the next of frame_count frames every step_fields fields.
#define LOADING_WORDS(vram_address, word_count, frame_values, frame_count, saved_words, step_fields)       \
	{ .kind = LOADING_KIND_WORDS, .fields = (step_fields),                                             \
	  .words = { .address = (vram_address), .values = (frame_values), .saved = (saved_words),          \
	             .words = (word_count), .frames = (frame_count) } }

/// A loading_piece_t: the colour offset offset_select (VDP2_SCRN_COFF_A or _B) goes from from_offset to to_offset in
/// field_count fields, the same on the three channels: 0 is the picture as it is, fade.h's FADE_TO_BLACK and
/// FADE_TO_WHITE the ends. The first V-blank-in writes from_offset and each of the next field_count one step, the
/// last to_offset, where it stays.
#define LOADING_FADE(offset_select, from_offset, to_offset, field_count)                                   \
	{ .kind = LOADING_KIND_FADE, .fields = 1,                                                          \
	  .fade = { .select = (offset_select), .from = (from_offset), .to = (to_offset),                   \
	            .steps = (field_count) } }

/// Starts the pieces: their first step is at the next V-blank-in (a LOADING_WORDS's first frame, a LOADING_BLINK's
/// screens hidden), and the next ones by their fields. One set at a time: an assert stops a second start. The
/// screen has to be on already: a picture the program has asked for and the VDP2 doesn't show yet (vdp2_sync_wait,
/// vdp1_sync_wait) would show its scroll early.
///
/// @param pieces The pieces, the program's until loading_stop, at least one.
/// @param count How many.
///
/// ### Example
/// @code{.c}
/// static loading_piece_t pieces[] = { LOADING_SCROLL(VDP2_SCRN_NBG0, 1, FIX16(1.0f), 0) };
///
/// loading_start(pieces, 1);
/// @endcode
void loading_start(loading_piece_t *pieces, uint32_t count);

/// Stops the pieces and gives the screen back: at the next V-blank-in the registers are written as Janus's shadow
/// has them, and the colours and the words as loading_start found them. A fade isn't undone: its offset stays where
/// it got to, in the VDP2 and in the shadow. It returns after that, a field at most.
/// Nothing if it isn't on. The program calls it with V-blank-in's interrupt open (a mask under 15).
///
/// ### Example
/// @code{.c}
/// static loading_piece_t pieces[] = { LOADING_BLINK(VDP2_SCRN_NBG1, 30) };
///
/// loading_start(pieces, 1);
/// // ... the load ...
/// loading_stop();
/// @endcode
void loading_stop(void);

/// Whether the pieces are on: from loading_start to loading_stop's return.
///
/// @return true while they are.
///
/// ### Example
/// @code{.c}
/// if (loading_on()) {
/// 	loading_stop();
/// }
/// @endcode
bool loading_on(void);

/// The fields the pieces have moved in since loading_start, for a screen that stays a second at least. It keeps its
/// count after loading_stop.
///
/// @return How many V-blank-ins.
///
/// ### Example
/// @code{.c}
/// while (loading_fields_get() < 60) {
/// }
/// loading_stop();
/// @endcode
uint32_t loading_fields_get(void);

/// Sends a fade that is on to another offset, from the one it is at: the next field_count V-blank-ins write one step
/// each, the last of them to. A fade on its way turns there, and one that ended starts again. Called before the first
/// V-blank-in of loading_start, the piece's from is still written first. The master CPU's, between loading_start and
/// loading_stop: it masks interrupts for a few instructions.
///
/// @param piece One of the pieces on, a LOADING_FADE.
/// @param to The offset to end at, -256 to 255.
/// @param field_count The fields it takes, at least 1.
///
/// ### Example
/// @code{.c}
/// static loading_piece_t pieces[] = { LOADING_FADE(VDP2_SCRN_COFF_A, 255, 0, 16) };
///
/// loading_start(pieces, 1);
/// // ... the load ...
/// loading_fade_to(&pieces[0], -255, 16);
/// @endcode
void loading_fade_to(loading_piece_t *piece, int16_t to, uint16_t field_count);

/// Whether a fade is at its end: the V-blank-in that wrote its last offset has run, and the field after it shows it.
/// The program waits for it with interrupts open (a mask under 15). It keeps its answer after loading_stop, which
/// leaves a fade that hadn't ended where it was.
///
/// @param piece A LOADING_FADE that loading_start took.
///
/// @return true once it is there.
///
/// ### Example
/// @code{.c}
/// static loading_piece_t pieces[] = { LOADING_FADE(VDP2_SCRN_COFF_A, 0, -255, 16) };
///
/// loading_start(pieces, 1);
/// while (!loading_fade_done(&pieces[0])) {
/// }
/// loading_stop();
/// @endcode
bool loading_fade_done(const loading_piece_t *piece);

__END_DECLS

#endif /* !_LAYER2D_LOADING_H_ */
