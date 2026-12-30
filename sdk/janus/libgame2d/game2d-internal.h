/**
 *    Name:         game2d-internal.h
 *    Description:  What libgame2d's files share (#46): the camera, the frame's hook, how the layer divides colour
 *                  RAM and the priorities, and the loads to VDP1 VRAM. Not installed.
 *    Version:      0.7.0
 *    Created:      30-11-2026
 *    Modified:     12-12-2026 (#720: the rotation map; #721: half-transparent sprites; #718: windows, blend, the back gradient and their VRAM; #717: the tables written with the registers; #716: the frame sync)
 *                  22-12-2026 (0.7.0: a load keeps the display off until its frame is shown, #920)
 *                  14-12-2026 (0.6.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#ifndef _GAME2D_INTERNAL_H_
#define _GAME2D_INTERNAL_H_

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "../liblayer2d/draw_list.h"
#include "../liblayer2d/scroll_plane.h"
#include "../liblayer2d/sprite_format.h"
#include "../liblayer2d/text.h"

#include "game2d.h"

// The right and bottom dots of the screen.
#define SCREEN_LAST_X		(GAME_WIDTH - 1)
#define SCREEN_LAST_Y		(GAME_HEIGHT - 1)

// Colour RAM in mode 1 (2048 RGB555 entries, VDP2 User's Manual ST-058-R2, 3.4, p. 43): the tile maps' palettes
// from the first entry, the 256-colour sprites' from the middle. Half each is a choice, not a hardware fact.
#define CRAM_MODE		VDP2_CRAM_MODE_1
#define CRAM_MAPS_FIRST		0
#define CRAM_SPRITES_FIRST	1024
#define CRAM_MAPS_COUNT		(CRAM_SPRITES_FIRST - CRAM_MAPS_FIRST)
// #720: the rotation map's palettes, the maps' last 256 entries (a screen's colour RAM offset is in 256 entries,
// CRAOFB, p. 217); the tile maps keep the rest while it is loaded.
#define CRAM_ROTATION_COUNT	256
#define CRAM_ROTATION_FIRST	(CRAM_SPRITES_FIRST - CRAM_ROTATION_COUNT)

// satasset's bits a dot of a tile map's tiles (tile4, tile8): the tile maps' and the rotation map's (#720).
#define BPP_16			4
#define BPP_256			8
// dbgio's 16 colours on the VDP2 with its default parameters, which the meter's text takes (libmeter): entries 2032
// to 2047 in mode 1 (dbgio.h; DEFAULT_NBGX_PAL, palette 127 of 16 colours, in kernel/dbgio/devices/vdp2.c). They are
// the last 16 of the fourth 256-colour sprite palette, and nothing keeps them for either (#406).
//? #355 may move them; this is where libgame2d looks for them, and the only place.
#define CRAM_DBGIO_FIRST	2032
#define CRAM_DBGIO_COUNT	16

// The priority numbers (ST-058-R2, p. 224: 1 the lowest, 7 the highest, 0 not displayed): the maps behind the
// sprites take 1 to GAME_TILE_MAPS_MAX in the order they were loaded, then come the sprites, then the maps in
// front of them, up to the last number.
#define PRIORITY_MAP_FIRST	1
#define PRIORITY_SPRITES	(PRIORITY_MAP_FIRST + GAME_TILE_MAPS_MAX)
#define PRIORITY_FRONT_FIRST	(PRIORITY_SPRITES + 1)
#define PRIORITY_LAST		7
// #721: the sprite format's two priority levels, the sprites' and drawSpriteBlend's, whose number no tile map has, so
// the colour calculation takes those sprites alone (SPCTL SPCCCS "=", ST-058-R2 p. 205); the maps behind take 1 to
// the number of them, so with three or fewer the number under the sprites' is free, and with four there is none in
// front, so the number over theirs is (tile_map.c's _priorities_set).
#define SPRITE_LEVEL		0
#define SPRITE_LEVEL_BLEND	1
#define PRIORITY_BLEND_UNDER	(PRIORITY_SPRITES - 1)
#define PRIORITY_BLEND_OVER	PRIORITY_FRONT_FIRST

typedef struct game2d_state {
	// initGame was called.
	bool ready;
	// Between beginCamera and endCamera, and the camera; (0, 0) outside.
	bool camera_on;
	Camera camera;
	// Frames closed since initGame.
	uint32_t frame;
	// How endFrame shows the frames (setFrameSync, #716).
	FrameSync sync;
	// The sprite type in force (initGame), for a palette sprite's colour word.
	sprite_format_t format;
	// A load or unload of maps turned the display off (__game2d_display_hold): the next endFrame turns it on (#920).
	bool display_held;
	// A 256-colour sprite palette is on dbgio's colours (CRAM_DBGIO_FIRST): sprite.c's, for endFrame's check.
	bool dbgio_colors;
	// Called by endFrame before the frame closes, once a tile map was loaded: tile_map.c sets it, so a program
	// without tile maps doesn't link them.
	void (*frame_end)(void);
	// Called by endFrame once a frame is shown, once loadFontCache loaded a font: font_cache.c sets it (#1009).
	void (*fonts_next)(void);
	// Called by endFrame once the frame is counted, once a sound took another's slot: sound.c sets it, and keys the
	// new sound on (#1243).
	void (*sound_frame)(void);
	// Called in the VBLANK-IN where a frame's VDP2 registers are committed, once a line scroll was set (#717):
	// writes that frame's VRAM tables, so they change with the registers. shown: FRAME_SYNC_FIELD's, whose commit is
	// the frame before's (setFrameSync); tables_keep then keeps this frame's for the next. tile_map.c sets both.
	void (*tables_write)(bool shown);
	void (*tables_keep)(void);
	// The windows' line tables (screen_window.c, #718), as tables_write and tables_keep.
	void (*windows_write)(bool shown);
	void (*windows_keep)(void);
	// The rotation map's tables (rotation_map.c, #720), as tables_write and tables_keep.
	void (*rotation_write)(bool shown);
	void (*rotation_keep)(void);
} game2d_state_t;

// #718: the VDP2 VRAM libgame2d keeps for its tables, in VRAM-B1 under dbgio's top 4000H (liblayer2d's
// PLANE_LAYER_CONFIG_DEFAULT): the back gradient's colours, a word a line (ST-058-R2 Figure 7.4, p. 175), then each
// window's line table, two words a line (Figure 8.4, p. 185). The tile maps are placed around it once a call needs it
// (__game2d_tables_reserve).
#define GAME_TABLES_BANK		3
#define GAME_TABLES_BYTES		0x1000
#define GAME_TABLES_OFFSET		(0x20000 - 0x4000 - GAME_TABLES_BYTES)
#define GAME_GRADIENT_VRAM		VDP2_VRAM_ADDR(GAME_TABLES_BANK, GAME_TABLES_OFFSET)
#define GAME_GRADIENT_BYTES		(GAME_HEIGHT * 2)
#define GAME_WINDOW_LINE_BYTES		4
#define GAME_WINDOW_TABLE_VRAM(w)	VDP2_VRAM_ADDR(GAME_TABLES_BANK, GAME_TABLES_OFFSET + GAME_GRADIENT_BYTES + \
	    ((w) * GAME_HEIGHT * GAME_WINDOW_LINE_BYTES))
static_assert((GAME_GRADIENT_BYTES + (GAME_WINDOWS * GAME_HEIGHT * GAME_WINDOW_LINE_BYTES)) <= GAME_TABLES_BYTES,
    "the tables fit their VRAM");

// The number of drawSpriteBlend's level, for the maps behind there are now (frame.c): in Janus's VDP2 register
// shadow, the level's priority register and the colour calculation's condition.
extern void __game2d_blend_priority_set(uint32_t behind);

// Keeps GAME_TABLES_BYTES out of the tile maps' VRAM from now on, placing the maps again if any is loaded (tile_map.c).
extern void __game2d_tables_reserve(void);

// #720: a tile map asset's cells as liblayer2d names them (tile_map.c), for the tile maps and the rotation map.
extern void __game2d_map_cells(const TileMapAsset *asset, plane_cell_t *cells);
// The tile maps out of VRAM-A0 and A1 and the rotation map's colour RAM and tables, or back in, placing them again
// if any is loaded, and their priorities over RBG0's (tile_map.c).
extern void __game2d_rotation_reserve(bool on);
// endFrame's, before the frame's registers are committed: RBG0 shown if the frame drew it; and after, the next frame
// has drawn nothing (rotation_map.c).
extern void __game2d_rotation_frame_end(void);
extern void __game2d_rotation_frame_next(void);

extern game2d_state_t __game2d;

// Stops, naming the call, when initGame wasn't called.
#define GAME2D_READY(call)	assert(__game2d.ready && (call ": initGame first"))

// A load placed the VDP2's screens again (their registers committed now): FRAME_SYNC_FIELD's next endFrame commits the
// registers as they are, not its copy of the frame before's (frame.c, #716).
extern void __game2d_regs_fresh(void);
// Turns the display off and leaves it off until the next endFrame shows the frame, so a scene that places several maps
// has one dark span, not one a placement (#920). The registers are committed when it returns. The callers write VRAM with the display off, which the CPU reaches in any bank (ST-058-R2 p. 35),
// and commit their registers with a vdp2_sync of their own.
extern void __game2d_display_hold(void);

// Text's part of initGame: the built-in font, put in VDP1 VRAM.
extern void __game2d_text_init(void);

// A font drawn from a cache (loadFontCache, font_cache.c, #1009). text.c calls what it does through it, so a program
// whose fonts are all whole doesn't link the cache. draw: the string cut to the screen, whether it was drawn.
struct game2d_font_cache {
	bool (*draw)(struct game2d_font_cache *cache, const char *text, int32_t x, int32_t y);
	void (*unload)(struct game2d_font_cache *cache);
};

// The screen, as liblayer2d's text cuts a string to it (text.c).
extern const text_box_t __game2d_text_screen;

// Copies to VDP1 VRAM now, size bytes, a multiple of 4, as src and dst are.
extern void __game2d_load(uint32_t dst, const void *src, uint32_t size);

// Stops on a colour the VDP1 wouldn't take as one.
static inline void
__game2d_color_check(Color color)
{
	// With the MSB clear the word is a colour bank code, not a colour (VDP1 User's Manual ST-013-R3, Table 6.3,
	// p. 98).
	assert(((color & COLOR_OPAQUE) != 0) && "game2d: a colour without COLOR_OPAQUE (COLOR_RGB sets it)");
	(void)color;
}

// The box of width x height dots at (x, y), in screen dots, has a dot on the screen.
static inline bool
__game2d_visible(int x, int y, int width, int height)
{
	return (x <= SCREEN_LAST_X) && (y <= SCREEN_LAST_Y) && (x + width > 0) && (y + height > 0);
}

#endif /* !_GAME2D_INTERNAL_H_ */
