/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_DBGIO_H_
#define _JANUS_KERNEL_DBGIO_H_

/// @file
/// @brief Declares the debug I/O (dbgio) subsystem: devices, fonts, colour RAM claims and output.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/color.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

// DBGIO_DEV_VDP2 and DBGIO_DEV_VDP2_ASYNC, with their default parameters, take NBG3 for themselves, at priority
// 7, from dbgio_dev_init to dbgio_dev_deinit, which gives it back. Their characters and page are in VRAM-B1's
// last DBGIO_VDP2_DEFAULT_SIZE bytes. On a screen of 640 or 704 dots, wider than their page's 512, they take the
// last DBGIO_VDP2_WIDE_SIZE: a blank page below shows there from dot 512, where the page started again and the
// text showed twice (#444). The text is still the page's 64 columns. dbgio_vdp2_default_size() is the number for
// the TV mode in force: a program with a wide mode sets it before it starts dbgio and places its own data. The 2D
// layer does it by itself, and takes a reserve of DBGIO_VDP2_DEFAULT_SIZE in that bank, its default config's, as
// dbgio's.
//? A program that goes from a narrow mode to a wide one with dbgio started has its data below dbgio's bytes
//? written over at dbgio's next print: nothing checks it.
// NBG3 reads one pattern name and one character from B1 a cycle. Alone in a
// normal mode these are in T7 and T3. In hi-res and exclusive monitor modes, where T4 to T7 don't exist, they
// are in T0 and T1.
//
// They work beside the program's own planes (#345; pages are ST-058-R2's). dbgio never replaces one of the
// program's reads, and liblayer2d never removes dbgio's. What can't be done stops with an assert that says why:
// - Started before the planes, dbgio's reads are planned with theirs. plane_layer_set does it by itself, and
//   leaves NBG3 and dbgio's bytes as they are. plane_banks_set's program sets plane_banks_screens_t.dbgio. A set of
//   screens that can't be fed beside dbgio, or that wants NBG3, stops plane_banks_set. rotation_layer_set stops
//   with RBG1, or with RBG0's data in B1.
// - Started after the planes, dbgio moves nothing. It takes two of B1's timings that are free, not the ones
//   given to the CPU, in B1 or in B0: on the console a CPU timing in one half of a divided VRAM takes the other
//   half's read there, and the text isn't displayed (#1039). It stops in these cases:
//   - NBG3 is the program's.
//   - B1 is RBG0's or RBG1's (pp. 31, 49 and 149).
//   - Another screen's colours or reduction take NBG3 off the display (p. 61; Table 5.2, p. 130).
//   - Pattern names are read from VRAM-A1. Figure 3.3 (p. 33) allows them in one of A1 and B1.
//   - B1 has no two timings free that B0 doesn't give the CPU.
//   Pattern names in A1 and B1's timings are the plan's choice, unless the program fixed its banks. A plan with B0
//   among its CPU banks gives the CPU every timing neither B0 nor B1 reads. Starting
//   dbgio first, hidden with dbgio_display_set(false) if need be, lets the plan choose others. Its data isn't
//   moved either, so the planes must leave dbgio's bytes free (plane_layer_config_t.reserved, as the default
//   config does).
// - A screen counts as the program's if it is displayed, or if the cycle patterns have reads for it. A program
//   that is done with its planes calls vdp2_vram_cycp_clear before it starts dbgio.
// - A program that writes the cycle patterns itself after dbgio starts must keep NBG3's two reads in B1. Each
//   dbgio_flush that has something to write makes the checks above again. It also stops if the reads are gone,
//   and moves them if the TV mode changed to one without their timings, or if B0 gives the CPU one of them now.
//   Nothing checks between flushes.
// Without asserts (a Janus built with LIBJANUS_DEBUG_RELEASE=0), a dbgio that can't start writes nothing to the
// VDP2 and shows nothing. A flush's check changes nothing then, but still moves the reads when it can.
//? What the console shows with dbgio beside planes. It wasn't measured. The native emulator doesn't have p.
//? 33's rule (#342), so the rule is checked in the registers and not in the frame.
//
// Their colours (#355) are the font's DBGIO_VDP2_DEFAULT_COLOURS, in colour RAM's last 16 entries in the mode in
// force when dbgio starts (3.4 and Figure 3.10, pp. 43-44):
// - mode 0: entries 1008 to 1023, bytes 7E0H to 7FFH, which the VDP2 also writes at FE0H to FFFH;
// - mode 1: entries 2032 to 2047, bytes FE0H to FFFH;
// - mode 2: entries 1008 to 1023, bytes FC0H to FFFH, the font's RGB1555 colours as mode 2's long words.
// NBG3's colour RAM address offset (CRAOFA) is set to 0. A program sets its colour RAM mode before it starts
// dbgio: a font load in another mode stops with an assert.
// The libraries that write palettes (liblayer2d's planes, rotation screens and sprite_format) tell dbgio which
// colour RAM they take (dbgio_vdp2_cram_claim) before writing it. Palettes that take dbgio's colours stop with
// an assert, whichever comes first: the planes set while dbgio is started, or dbgio started after the planes.
// A program that writes colour RAM itself leaves those entries free. Before an assert or an exception shows its
// text, the screens are off and the palettes no longer count.
//? What a mode change after dbgio starts shows between two font loads. It isn't checked.
//
// With the program's own parameters (dbgio_vdp2_t), dbgio writes no cycle pattern, and the program sets its
// screen's reads. Before an assert or an exception shows its text, it turns every screen off and clears every
// bank's pattern, so its reads are dbgio's only (#344).
/// @brief VRAM bank B1, where dbgio's default characters and pattern names live.
#define DBGIO_VDP2_DEFAULT_BANK VDP2_VRAM_BANK_B1
/// @brief 0x4000 bytes at the end of bank B1 the default parameters take in a normal mode.
#define DBGIO_VDP2_DEFAULT_SIZE 0x4000UL
/// @brief 0x6000 bytes at the end of bank B1 the default parameters take in a wide mode.
#define DBGIO_VDP2_WIDE_SIZE 0x6000UL
// The default font's colours: one 16-colour palette (font/default_font.c).
/// @brief 16 colour RAM entries the default font's palette occupies.
#define DBGIO_VDP2_DEFAULT_COLOURS 16

// The libraries that tell dbgio the colour RAM their palettes take (#355).
/// @brief Identifies a library that claims colour RAM entries for its palettes.
typedef enum dbgio_vdp2_cram_user {
    /// @brief Colour RAM claimed by liblayer2d's scroll and normal planes.
    DBGIO_VDP2_CRAM_PLANES,
    /// @brief Colour RAM claimed by liblayer2d's rotation screens.
    DBGIO_VDP2_CRAM_ROTATION,
    /// @brief Colour RAM claimed by liblayer2d's sprites.
    DBGIO_VDP2_CRAM_SPRITES,
    /// @brief One past the last user; the number of colour RAM claim users.
    DBGIO_VDP2_CRAM_USERS
} dbgio_vdp2_cram_user_t;

/// @brief Identifies a dbgio output device.
typedef enum dbgio_dev {
    /// @brief No output device; dbgio writes nothing to hardware.
    DBGIO_DEV_NULL,
    /// @brief Output through VDP1.
    DBGIO_DEV_VDP1,
    /// @brief Output through VDP2, NBG3 at priority 7 in bank B1.
    DBGIO_DEV_VDP2,
    /// @brief Output through VDP2 with asynchronous writes.
    DBGIO_DEV_VDP2_ASYNC,
    /// @brief Output through the USB cart port.
    DBGIO_DEV_USB_CART,
    /// @brief Output through the Mednafen emulator's debug port.
    DBGIO_DEV_MEDNAFEN_DEBUG,
    /* The SCI of the CPU that writes, through the log's FIFO (devices/sci.c, #26) */
    /// @brief Output through the CPU's SCI, via the log's FIFO.
    DBGIO_DEV_SCI
} dbgio_dev_t;

/// @brief The number of dbgio devices.
#define DBGIO_DEV_COUNT 7

/// @brief A font: character generator data, palette data and palette indices.
typedef struct dbgio_font {
    /// @brief Pointer to the character generator bitmap data.
    const uint8_t *cg;
    /// @brief Size in bytes of the character generator data.
    size_t cg_size;
    /// @brief Pointer to the palette data.
    const uint16_t *pal;
    /// @brief Size in bytes of the palette data.
    size_t pal_size;
    /// @brief Colour RAM entry index for the foreground palette.
    uint8_t fg_pal;
    /// @brief Colour RAM entry index for the background palette.
    uint8_t bg_pal;
} dbgio_font_t;

/// @brief The default font's glyphs: code page 437's 256 codes, ASCII's at their own numbers.
#define DBGIO_FONT_DEFAULT_GLYPHS 256
/// @brief Dots a side of a glyph of the default font.
#define DBGIO_FONT_DEFAULT_SIZE 8
/// @brief Bytes of a glyph of the default font: a byte a row from the top, bit 0 the leftmost dot, 1 a dot of ink.
#define DBGIO_FONT_DEFAULT_GLYPH_BYTES 8

/// @brief The font of Janus's console and of its screen for asserts and exceptions, for a program's own text.
/// @details Needs no dbgio_init and starts nothing: it is constant data, one copy of it whoever uses it (2 KB, which
/// a program that keeps the crash's screen already has). cg points to DBGIO_FONT_DEFAULT_GLYPHS glyphs one after
/// another, cg_size bytes of them. The dots are 1 bit each, so the program expands them to its screen's or
/// sprite's format. A row's bits go the other way round from the VDPs' dots: bit 0 is the leftmost dot, while in a
/// pattern the leftmost dot is in the highest bits.
/// @return The font; never NULL.
///
/// ### Example
/// @code{.c}
/// // The letter A as a 4 bits a dot character pattern, its ink in colour 1
/// const uint8_t *glyph = &dbgio_font_default_get()->cg['A' * DBGIO_FONT_DEFAULT_GLYPH_BYTES];
/// uint8_t pattern[DBGIO_FONT_DEFAULT_SIZE * DBGIO_FONT_DEFAULT_SIZE / 2];
///
/// for (uint32_t i = 0; i < sizeof(pattern); i++) {
///     const uint8_t dots = glyph[i / 4] >> ((i % 4) * 2);
///     pattern[i] = ((dots & 1) << 4) | ((dots >> 1) & 1);
/// }
/// @endcode
extern const dbgio_font_t *dbgio_font_default_get(void);

/// @brief Maps a glyph to a pattern name in VRAM for VDP2 dbgio.
typedef struct dbgio_vdp2_charmap {
    /// @brief Pattern name data in VRAM for this glyph.
    uint16_t pnd;
} dbgio_vdp2_charmap_t;

/// @brief VDP2 dbgio parameters: font, character map, cell format and normal map.
typedef struct dbgio_vdp2 {
    /// @brief Pointer to the font used by dbgio.
    const dbgio_font_t *font;
    /// @brief Pattern name table for the font's glyphs (dbgio_vdp2_charmap_t).
    const dbgio_vdp2_charmap_t *font_charmap;

    /// @brief Cell format for the font's character cells.
    const vdp2_scrn_cell_format_t *cell_format;
    /// @brief Normal map for the font's characters.
    const vdp2_scrn_normal_map_t *normal_map;
} dbgio_vdp2_t;

/// @brief Marks dbgio initialized and starts the null device.
/// @details Calls dbgio_dev_default_init(DBGIO_DEV_NULL). Does nothing if already called.
///
/// ### Example
/// @code{.c}
/// dbgio_init();
/// @endcode
extern void dbgio_init(void);

/// @brief Selects a device and calls its init with the given parameters.
/// @details Deinitializes the current device first when it differs. Requires dbgio_init.
/// @param dev The device to select.
/// @param params Device parameters, or NULL for the device's own defaults.
///
/// ### Example
/// @code{.c}
/// dbgio_dev_init(DBGIO_DEV_VDP2, NULL);
/// @endcode
extern void dbgio_dev_init(dbgio_dev_t dev, const void *params);
/// @brief Selects a device with its default parameters.
/// @details Calls dbgio_dev_init with the device's default_params.
/// @param dev The device to select.
///
/// ### Example
/// @code{.c}
/// dbgio_dev_default_init(DBGIO_DEV_VDP2);
/// @endcode
extern void dbgio_dev_default_init(dbgio_dev_t dev);
/// @brief Calls the current device's deinit and clears the selected device.
/// @details Does nothing when no device is selected. Requires dbgio_init.
///
/// ### Example
/// @code{.c}
/// dbgio_dev_deinit();
/// @endcode
extern void dbgio_dev_deinit(void);
/// @brief Returns the currently selected device.
/// @details Requires dbgio_init.
/// @return The selected device, or DBGIO_DEV_NULL when none is selected.
///
/// ### Example
/// @code{.c}
/// dbgio_dev_t dev = dbgio_dev_selected_get();
/// @endcode
extern dbgio_dev_t dbgio_dev_selected_get(void);

// Whether a VDP2 device is started with its default parameters, so that NBG3, its two reads and its bytes in
// DBGIO_VDP2_DEFAULT_BANK are dbgio's (#345). liblayer2d plans its planes by it.
/// @brief Whether a VDP2 device is started with its default parameters.
/// @details True when NBG3, its two reads and its bytes in DBGIO_VDP2_DEFAULT_BANK are dbgio's.
/// liblayer2d plans its planes by this.
/// @return True when a VDP2 device uses default parameters.
///
/// ### Example
/// @code{.c}
/// bool started = dbgio_vdp2_default_started();
/// @endcode
extern bool dbgio_vdp2_default_started(void);

// The bytes at the end of DBGIO_VDP2_DEFAULT_BANK the default parameters take in the TV mode in force:
// DBGIO_VDP2_WIDE_SIZE on a screen of 640 or 704 dots, DBGIO_VDP2_DEFAULT_SIZE on the others (#444).
/// @brief Bytes at the end of DBGIO_VDP2_DEFAULT_BANK the default takes.
/// @details Returns DBGIO_VDP2_WIDE_SIZE on a screen of 640 or 704 dots,
/// DBGIO_VDP2_DEFAULT_SIZE otherwise.
/// @return The byte count for the TV mode in force.
///
/// ### Example
/// @code{.c}
/// uint32_t sz = dbgio_vdp2_default_size();
/// @endcode
extern uint32_t dbgio_vdp2_default_size(void);

// An opaque colour behind the default font's text (#445), for text over a light picture: every cell dbgio has
// written, spaces too, is solid in it; the cells nothing was written to, or that were erased, stay transparent. Its
// colour RAM entry is one of dbgio's DBGIO_VDP2_DEFAULT_COLOURS, so it takes no other. dbgio_vdp2_background_clear
// goes back to the picture showing through, which is how dbgio starts. Both take effect at the next
// dbgio_dev_font_load. The program's own parameters (dbgio_vdp2_t) have their font's bg_pal for this.
/// @brief Sets an opaque colour behind the default font's text.
/// @details Every cell dbgio has written is solid in this colour. Takes effect
/// at the next dbgio_dev_font_load.
/// @param colour The colour, written into one of dbgio's DBGIO_VDP2_DEFAULT_COLOURS entries.
///
/// ### Example
/// @code{.c}
/// rgb1555_t colour = { 0 };
/// dbgio_vdp2_background_set(colour);
/// @endcode
extern void dbgio_vdp2_background_set(rgb1555_t colour);
/// @brief Clears the background so the picture shows through again.
/// @details Goes back to the default state. Takes effect at the next
/// dbgio_dev_font_load.
///
/// ### Example
/// @code{.c}
/// dbgio_vdp2_background_clear();
/// @endcode
extern void dbgio_vdp2_background_clear(void);

// The colour RAM a library's palettes take, [first, end) as CPU addresses (vdp2_cram_t), in place of what that
// library told before; an empty range gives it all back. Called before the palettes are written: it stops with an
// assert when they take dbgio's colours while dbgio is started, and dbgio_dev_default_init stops when one does.
/// @brief Records the colour RAM range a library's palettes take.
/// @details Replaces the previous range. Asserts when the range overlaps dbgio's
/// colours while dbgio is started, unless dbgio_vdp2_cram_shared_set(true) was called.
/// @param user The library claiming colour RAM.
/// @param first First CPU address of the range.
/// @param end CPU address past the range's end; first == end gives the library's range back.
///
/// ### Example
/// @code{.c}
/// dbgio_vdp2_cram_claim(DBGIO_VDP2_CRAM_PLANES, VDP2_CRAM_ADDR(0), VDP2_CRAM_ADDR(256));
/// @endcode
extern void dbgio_vdp2_cram_claim(dbgio_vdp2_cram_user_t user, vdp2_cram_t first, vdp2_cram_t end);

// For a library that shares dbgio's colours with the palettes on purpose and puts each back itself (libmeter,
// which swaps them as its text is shown or hidden): with true, the claims above stop nothing. __reset, before an
// assert's or an exception's text, sets it back to false.
/// @brief Sets whether colour RAM claims overlap dbgio's colours.
/// @details With true, dbgio_vdp2_cram_claim stops nothing; an assert's or exception's text sets it
/// back to false.
/// @param shared True to allow overlaps, false to assert on them.
///
/// ### Example
/// @code{.c}
/// dbgio_vdp2_cram_shared_set(true);
/// @endcode
extern void dbgio_vdp2_cram_shared_set(bool shared);

/// @brief Calls the current device's font_load.
/// @details Requires dbgio_init and a selected device.
///
/// ### Example
/// @code{.c}
/// dbgio_dev_font_load();
/// @endcode
extern void dbgio_dev_font_load(void);

/// @brief Shows or hides the current device's output.
/// @details Requires dbgio_init and a selected device.
/// @param display True to show, false to hide.
///
/// ### Example
/// @code{.c}
/// dbgio_display_set(false);
/// @endcode
extern void dbgio_display_set(bool display);

/// @brief Writes a string to the current device.
/// @details Does nothing when the device has no puts or the string is empty.
/// @param buffer The string to write.
///
/// ### Example
/// @code{.c}
/// dbgio_puts("hello");
/// @endcode
extern void dbgio_puts(const char *buffer);
/// @brief Writes formatted output to the current device.
/// @details Does nothing when the device has no printf.
/// @param format Printf-style format string.
///
/// ### Example
/// @code{.c}
/// dbgio_printf("val %d\n", 42);
/// @endcode
extern void dbgio_printf(const char *format, ...) __printflike(1, 2);
/// @brief Flushes the current device's pending output.
/// @details Requires dbgio_init and a selected device. The VDP2 devices send the
/// rows written since the last flush, not the whole page (#952).
///
/// ### Example
/// @code{.c}
/// dbgio_flush();
/// @endcode
extern void dbgio_flush(void);

__END_DECLS

#endif /* !_JANUS_KERNEL_DBGIO_H_ */
