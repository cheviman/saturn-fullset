/**
 *    Name:         notice.h
 *    Description:  The screens every game needs (#1095): the RAM cartridge isn't there, the disc can't be read, the backup
 *                  memory is full, unformatted or failing, the game stopped by an error of its own. A text on a screen of
 *                  its own, that waits for A and gives the program's screen back or never returns.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.2.0: notice_halt, #1204)
 *    Author:       Sebastian Toyos
 *
 *    A game's start, whole:
 *
 *        input_init();
 *        dram_cart_init();
 *        notice_cartridge_need(0x400000);                        // no 4 MB cartridge: it says so, and doesn't return
 *        if (fs_load("LEVEL1.BIN", level, sizeof(level), NULL) != FS_LOAD_OK) {
 *            notice_stop(notice_text_get(NOTICE_DISC));          // neither does this one
 *        }
 *        save_init(&save_work);
 *        notice_save_ask(save_read(SAVE_DEVICE_INTERNAL, "MYGAME", &progress, sizeof(progress), NULL));
 *        // full, unformatted or failing: it says which, waits for A, and the game goes on without saving
 *
 *    The texts, the letters and the background are Janus's own and in the program: nothing is read from the disc, which
 *    may be what is wrong. notice_text_set replaces a text (another language, the game's words), and notice_style_set the
 *    letters and the background, with the game's as saturn_add_asset makes them. Those have to be in the program or in work
 *    RAM: what the game keeps in the cartridge isn't there when the cartridge isn't.
 *
 *    The pad: A of any pad. It has to be let go before it counts, so one held since the power-on doesn't skip the screen,
 *    and let go again before notice_ask returns, so the game doesn't take the press as its own.
 *
 *    The screen: it keeps the program's TV mode, and draws at 320 or 352 dots a line in the high-resolution ones too. The
 *    VDP2's registers are written to the VDP2 itself, each field: Janus's shadow, what vdp2_sync commits, stays the
 *    program's, and notice_ask puts it back at the end. The end of VRAM-B1 and the first palettes of colour RAM are the
 *    notice's meanwhile, and are given back as they were. The display is off for some fields as it comes and as it goes.
 *
 *    What the program does:
 *    - it has nothing on its way to the screen (vdp2_sync_wait, vdp1_sync_wait, no DMA queued), and loading_stop called;
 *    - what its V-blank handlers do goes on meanwhile. They may write the shadow, but not that VRAM nor those colours;
 *    - sound goes on as it was: a game that stops silences its own.
 *
 *    A game that finds its end in the middle of a frame, or in an interrupt's handler (a disc that no longer reads, a
 *    watch over waits that don't end), has none of that: it calls notice_halt, which takes the machine as it is.
 *
 *    It isn't the crash's screen, which an exception or an assert puts up for the programmer, with the registers.
 */

/**
 * @file
 * @brief The screens every game needs (#1095): the RAM cartridge isn't there, the disc can't be read, the backup memory is
 * full, unformatted or failing, the game stopped by an error of its own. notice_ask waits for A and gives the program's
 * screen back; notice_stop never returns, nor does notice_halt, which is called from anywhere.
 */

#ifndef _LAYER2D_NOTICE_H_
#define _LAYER2D_NOTICE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/color.h>
#include <gamemath/fix16.h>
#include <save.h>

#include "text.h"

__BEGIN_DECLS

/// The texts Janus brings, in English: notice_text_get gives them, notice_text_set replaces them.
typedef enum notice_id {
	/// The game needs a RAM cartridge, 1 MB or 4 MB, and there is none.
	NOTICE_CARTRIDGE_1MB,
	/// The game needs the 4 MB RAM cartridge, and there is none or it is the 1 MB one.
	NOTICE_CARTRIDGE_4MB,
	/// The disc can't be read.
	NOTICE_DISC,
	/// The backup memory has no room (SAVE_NO_SPACE): the only one that erasing a file solves.
	NOTICE_SAVE_FULL,
	/// The backup memory isn't formatted (SAVE_UNFORMATTED).
	NOTICE_SAVE_UNFORMATTED,
	/// The backup memory gave any other error.
	NOTICE_SAVE_ERROR,
	/// The game stopped by an error of its own.
	NOTICE_ERROR,
	/// What notice_ask writes under its text.
	NOTICE_PRESS_A,
	/// How many there are.
	NOTICE_COUNT
} notice_id_t;

/// The most bytes of a text, its NUL and NOTICE_PRESS_A's included.
#define NOTICE_TEXT_MAX		1024
/// The most different cells a text's letters take: a letter 8 dots high is one, one 16 high two.
#define NOTICE_CELLS_MAX	128
/// The most 16-colour palettes of a background.
#define NOTICE_PALETTES_MAX	14

/// A background: 16-colour tiles and their map, as saturn_add_asset's tile4 writes them, repeated over the whole screen, on
/// a back screen of one colour or that goes from one to another. NOTICE_BACKGROUND fills one.
typedef struct notice_background {
	/** The tiles, tile_bytes bytes. */
	const uint8_t *tiles;
	/** The tiles' size in bytes: 96 KB with the map's page at the most, less with tiles of 16 dots. */
	uint32_t tile_bytes;
	/** The map: two-word pattern names, their characters and palettes from 0. */
	const uint32_t *map;
	/** The map's width in tiles. It meets itself with no seam when it divides the plane's 512 dots. */
	uint16_t map_width;
	/** The map's height in tiles, as map_width. */
	uint16_t map_height;
	/** The palettes, 16 colours each. The first colour of each is see-through: the back screen. */
	const uint16_t *palette;
	/** How many palettes: 1 to NOTICE_PALETTES_MAX. */
	uint8_t palettes;
	/** A tile's side in dots: 8 or 16. */
	uint8_t tile_side;
	/** How much of the back screen shows through the tiles, in 32nds: 0 (none) to 31. */
	uint8_t blend;
	/** The back screen's colour on the first line. */
	rgb1555_t back_top;
	/** And on the last one: the lines between go from one to the other. */
	rgb1555_t back_bottom;
	/** The dots it moves each field, to the left. */
	fix16_t step_x;
	/** The dots it moves each field, up. */
	fix16_t step_y;
} notice_background_t;

/// The notice_background_t of the tile set satasset wrote as \<sym\>, its header included, on a back screen of one colour:
/// NOTICE_BACKGROUND(sky, SKY, RGB1555_INITIALIZER(1, 0, 0, 8), FIX16(0.5f), 0).
#define NOTICE_BACKGROUND(sym, SYM, back, dx, dy)                                                          \
	{ .tiles = (sym), .tile_bytes = SYM##_TILES * SYM##_TILE_SIZE, .map = sym##_map,                   \
	  .map_width = SYM##_MAP_WIDTH, .map_height = SYM##_MAP_HEIGHT, .palette = sym##_palette,          \
	  .palettes = SYM##_PALETTES, .tile_side = SYM##_TILE_SIDE, .back_top = back,                      \
	  .back_bottom = back, .step_x = (dx), .step_y = (dy) }

/// How the screens look. What is NULL is Janus's own.
typedef struct notice_style {
	/** The letters: a font 8 dots wide and 8, 16, 24... high, widths NULL (TEXT_FONT). */
	const text_font_t *font;
	/** The letters' 16 colours; needed with a font. */
	const uint16_t *palette;
	/** The 16 colours of the text's first paragraph and of NOTICE_PRESS_A; NULL with a font: palette's. */
	const uint16_t *title_palette;
	/** The background. */
	const notice_background_t *background;
} notice_style_t;

/// Changes how the next notices look.
///
/// @param style The game's letters and background, which stays the program's and in memory; NULL for Janus's own.
///
/// ### Example
/// @code{.c}
/// extern const text_font_t font;      // made with TEXT_FONT
/// extern const uint16_t font_palette[16];
/// static const notice_style_t style = { .font = &font, .palette = font_palette };
///
/// notice_style_set(&style);
/// @endcode
void notice_style_set(const notice_style_t *style);

/// Replaces one of the texts.
///
/// @param id Which one.
/// @param text UTF-8, as notice_ask takes it; it stays in memory. NULL for Janus's own.
///
/// ### Example
/// @code{.c}
/// notice_text_set(NOTICE_DISC, "No se puede leer el disco\n\nLímpielo y vuelva a probar");
/// @endcode
void notice_text_set(notice_id_t id, const char *text);

/// One of the texts: Janus's own, or what notice_text_set put in its place.
///
/// @param id Which one.
/// @return The text.
///
/// ### Example
/// @code{.c}
/// notice_stop(notice_text_get(NOTICE_ERROR));
/// @endcode
const char *notice_text_get(notice_id_t id);

/// Shows a text with NOTICE_PRESS_A under it, waits for A and gives the screen back. A held since before has to be let go
/// first, and it returns once A is let go again. It starts the pads (input_init) if the program hasn't, and is called with
/// interrupts open.
///
/// The lines are centred, and one wider than the screen is broken as text_wrap does. A blank line ends the first
/// paragraph, which has the title's colours. Janus's own letters are ASCII's and most of Western Europe's; a character the
/// font lacks is a '?'.
///
/// What the notice covers of VRAM and colour RAM is kept in malloc's heap meanwhile: 20 KB with Janus's own background.
/// With a game's, 14 KB, its tiles, and its map's page: 16 KB with tiles of 8 dots, 4 KB with tiles of 16.
///
/// @param text The text, UTF-8.
/// @return true, or false when the heap hadn't that room: the text was shown and A pressed all the same, but the end of
/// VRAM-B1 and the first palettes are the notice's still, and the program loads them again.
///
/// ### Example
/// @code{.c}
/// notice_ask("Two players only\n\nPlug in the second pad");
/// @endcode
bool notice_ask(const char *text);

/// Shows a text and never returns: the console's reset or power button is the way out. It needs no interrupt, no heap and
/// nothing of the program's but the text and the style.
///
/// @param text The text, as notice_ask's.
///
/// ### Example
/// @code{.c}
/// extern bool level_right;
///
/// if (!level_right) {
/// 	notice_stop(notice_text_get(NOTICE_ERROR));
/// }
/// @endcode
void notice_stop(const char *text) __noreturn;

/// As notice_stop, from anywhere and with anything half done: an interrupt's handler, a V-blank-in's with a VDP1 list
/// being sent, a DMA in progress and the slave SH-2 in a job included. Never returns.
///
/// It masks this CPU's interrupts, turns the slave SH-2 and the sound CPU off, mutes the SCSP, stops the SCU's DMA and
/// DSP (what is in progress or on standby is waited for: a transfer isn't cut halfway) and this CPU's DMA, leaves the
/// VDP1's last picture on the screen, and writes the text with this CPU alone, polling. An INTBACK or another SMPC
/// command in its way is waited for or broken off.
///
/// With picture, the program's screens stay behind the text, darker, the text on NBG3:
/// - they are the VDP2's registers as the program's shadow has them, what it changed since its last commit included;
/// - a screen with reads in VRAM-B1 (in VRAM-B, when B isn't in two) is turned off, as are RBG1, and NBG1 where it
///   keeps NBG3 off (2,048 colours or more, or reduced to a quarter);
/// - 20 KB from 18000H of VRAM-B1 and the last two 16-colour palettes of colour RAM are the text's;
/// - in the high-resolution modes the letters are half as wide.
///
/// @param text The text, as notice_ask's.
/// @param picture true to keep the program's picture, darker; false for the notices' background.
///
/// ### Example
/// @code{.c}
/// // In a V-blank-in handler that found the game standing still
/// extern uint32_t still_fields;
///
/// if (still_fields > 600) {
/// 	notice_halt(notice_text_get(NOTICE_ERROR), true);
/// }
/// @endcode
void notice_halt(const char *text, bool picture) __noreturn;

/// Tells the player why the game can't be saved, if it can't, by the status of the save API's call: NOTICE_SAVE_FULL for
/// SAVE_NO_SPACE, NOTICE_SAVE_UNFORMATTED for SAVE_UNFORMATTED, NOTICE_SAVE_ERROR for any other, through notice_ask.
/// SAVE_OK and SAVE_NOT_FOUND, a game never saved yet, show nothing.
///
/// @param status What save_read, save_write or another call of save.h returned.
/// @return true when there was nothing to tell.
///
/// ### Example
/// @code{.c}
/// extern uint32_t progress;
/// const bool saving = notice_save_ask(save_write(SAVE_DEVICE_INTERNAL, "MYGAME", NULL, BUP_LANG_ENGLISH, &progress,
///     sizeof(progress), true));
/// @endcode
bool notice_save_ask(save_status_t status);

/// Goes on if there is a RAM cartridge of that size at least (dram_cart_size_get); if not, NOTICE_CARTRIDGE_1MB or
/// NOTICE_CARTRIDGE_4MB through notice_stop. Called after dram_cart_init.
///
/// @param bytes What the game needs: up to 0x100000 any of the two will do, and over that the 4 MB one.
///
/// ### Example
/// @code{.c}
/// dram_cart_init();
/// notice_cartridge_need(0x400000);
/// @endcode
void notice_cartridge_need(size_t bytes);

__END_DECLS

#endif /* !_LAYER2D_NOTICE_H_ */
