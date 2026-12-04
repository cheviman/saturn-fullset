/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_KERNEL_DBGIO_H_
#define _JANUS_KERNEL_DBGIO_H_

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
//   given to the CPU. It stops in these cases:
//   - NBG3 is the program's.
//   - B1 is RBG0's or RBG1's (pp. 31, 49 and 149).
//   - Another screen's colours or reduction take NBG3 off the display (p. 61; Table 5.2, p. 130).
//   - Pattern names are read from VRAM-A1. Figure 3.3 (p. 33) allows them in one of A1 and B1.
//   - B1 has no two timings free.
//   Pattern names in A1 and B1's timings are the plan's choice, unless the program fixed its banks. Starting
//   dbgio first, hidden with dbgio_display_set(false) if need be, lets the plan choose others. Its data isn't
//   moved either, so the planes must leave dbgio's bytes free (plane_layer_config_t.reserved, as the default
//   config does).
// - A screen counts as the program's if it is displayed, or if the cycle patterns have reads for it. A program
//   that is done with its planes calls vdp2_vram_cycp_clear before it starts dbgio.
// - A program that writes the cycle patterns itself after dbgio starts must keep NBG3's two reads in B1. Each
//   dbgio_flush that has something to write makes the checks above again. It also stops if the reads are gone,
//   and moves them if the TV mode changed to one without their timings. Nothing checks between flushes.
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
#define DBGIO_VDP2_DEFAULT_BANK VDP2_VRAM_BANK_B1
#define DBGIO_VDP2_DEFAULT_SIZE 0x4000UL
#define DBGIO_VDP2_WIDE_SIZE 0x6000UL
// The default font's colours: one 16-colour palette (font/default_font.c).
#define DBGIO_VDP2_DEFAULT_COLOURS 16

// The libraries that tell dbgio the colour RAM their palettes take (#355).
typedef enum dbgio_vdp2_cram_user {
    DBGIO_VDP2_CRAM_PLANES,
    DBGIO_VDP2_CRAM_ROTATION,
    DBGIO_VDP2_CRAM_SPRITES,
    DBGIO_VDP2_CRAM_USERS
} dbgio_vdp2_cram_user_t;

typedef enum dbgio_dev {
    DBGIO_DEV_NULL,
    DBGIO_DEV_VDP1,
    DBGIO_DEV_VDP2,
    DBGIO_DEV_VDP2_ASYNC,
    DBGIO_DEV_USB_CART,
    DBGIO_DEV_MEDNAFEN_DEBUG,
    /* The SCI of the CPU that writes, through the log's FIFO (devices/sci.c, #26) */
    DBGIO_DEV_SCI
} dbgio_dev_t;

#define DBGIO_DEV_COUNT 7

typedef struct dbgio_font {
    const uint8_t *cg;
    size_t cg_size;
    const uint16_t *pal;
    size_t pal_size;
    uint8_t fg_pal;
    uint8_t bg_pal;
} dbgio_font_t;

typedef struct dbgio_vdp2_charmap {
    uint16_t pnd;
} dbgio_vdp2_charmap_t;

typedef struct dbgio_vdp2 {
    const dbgio_font_t *font;
    const dbgio_vdp2_charmap_t *font_charmap;

    const vdp2_scrn_cell_format_t *cell_format;
    const vdp2_scrn_normal_map_t *normal_map;
} dbgio_vdp2_t;

extern void dbgio_init(void);

extern void dbgio_dev_init(dbgio_dev_t dev, const void *params);
extern void dbgio_dev_default_init(dbgio_dev_t dev);
extern void dbgio_dev_deinit(void);
extern dbgio_dev_t dbgio_dev_selected_get(void);

// Whether a VDP2 device is started with its default parameters, so that NBG3, its two reads and its bytes in
// DBGIO_VDP2_DEFAULT_BANK are dbgio's (#345). liblayer2d plans its planes by it.
extern bool dbgio_vdp2_default_started(void);

// The bytes at the end of DBGIO_VDP2_DEFAULT_BANK the default parameters take in the TV mode in force:
// DBGIO_VDP2_WIDE_SIZE on a screen of 640 or 704 dots, DBGIO_VDP2_DEFAULT_SIZE on the others (#444).
extern uint32_t dbgio_vdp2_default_size(void);

// An opaque colour behind the default font's text (#445), for text over a light picture: every cell dbgio has
// written, spaces too, is solid in it; the cells nothing was written to, or that were erased, stay transparent. Its
// colour RAM entry is one of dbgio's DBGIO_VDP2_DEFAULT_COLOURS, so it takes no other. dbgio_vdp2_background_clear
// goes back to the picture showing through, which is how dbgio starts. Both take effect at the next
// dbgio_dev_font_load. The program's own parameters (dbgio_vdp2_t) have their font's bg_pal for this.
extern void dbgio_vdp2_background_set(rgb1555_t colour);
extern void dbgio_vdp2_background_clear(void);

// The colour RAM a library's palettes take, [first, end) as CPU addresses (vdp2_cram_t), in place of what that
// library told before; an empty range gives it all back. Called before the palettes are written: it stops with an
// assert when they take dbgio's colours while dbgio is started, and dbgio_dev_default_init stops when one does.
extern void dbgio_vdp2_cram_claim(dbgio_vdp2_cram_user_t user, vdp2_cram_t first, vdp2_cram_t end);

// For a library that shares dbgio's colours with the palettes on purpose and puts each back itself (libmeter,
// which swaps them as its text is shown or hidden): with true, the claims above stop nothing. __reset, before an
// assert's or an exception's text, sets it back to false.
extern void dbgio_vdp2_cram_shared_set(bool shared);

extern void dbgio_dev_font_load(void);

extern void dbgio_display_set(bool display);

extern void dbgio_puts(const char *buffer);
extern void dbgio_printf(const char *format, ...) __printflike(1, 2);
extern void dbgio_flush(void);

__END_DECLS

#endif /* !_JANUS_KERNEL_DBGIO_H_ */
