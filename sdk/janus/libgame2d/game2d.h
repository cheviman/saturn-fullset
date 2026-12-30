/**
 *    Name:         game2d.h
 *    Description:  libgame2d, the high-level layer (#46): a game talks about the game, not the chips. One call draws
 *                  a thing, in immediate mode: each draw call adds commands to the frame's VDP1 list, and endFrame
 *                  closes the list, changes the frame buffers and reads the pads. It stands on liblayer2d and
 *                  libjanus, and a game can call those too (below).
 *    Version:      0.16.0
 *    Created:      30-11-2026
 *    Modified:     30-12-2026 (0.16.0: sound priorities, playSoundPriority, #1243);
 *                  27-12-2026 (0.15.0: TILE_MAP_ASSET_NAMED, a map drawn apart over another's tiles, #1077);
 *                  26-12-2026 (0.14.0: tile maps over one tile set, its tiles in VRAM once, #1074);
 *                  24-12-2026 (0.13.0: loadFontCache, a font too large for VDP1 VRAM, #1009);
 *                  24-12-2026 (0.12.0: startLoading, a loading screen that moves by itself, #914);
 *                  24-12-2026 (0.11.0: an animation's frames each with its own length, AnimationStep, #691);
 *                  22-12-2026 (0.10.0: setRotationMapOutside, #857);
 *                  22-12-2026 (0.9.1: the display stays off from a load to its frame, #920);
 *                  21-12-2026 (0.9.0: drawTriangle and drawQuad, #872; how a game saves, #858; a mosaic's size is
 *                  every map's that has one, #859; the rotation map's point anywhere, #862);
 *                  21-12-2026 (0.8.6: the costs of the calls that draw, #929; 0.8.5: the erase's rows are Janus's
 *                  vdp1_sync_erase_rows_get, 179 on NTSC, #924);
 *                  18-12-2026 (0.8.4: #875 the sprite, sound, music and font load examples load in a function, as the
 *                  tile map's; examples under ### Example, which clangd's hover shows as a title, #867; an example for
 *                  every function, #44);
 *                  17-12-2026 (0.8.3: #855 the tile map examples' names clear of satasset's, which
 *                  TileMapAsset lists);
 *                  14-12-2026 (0.8.2: #604 the change at VBLANK-OUT, the Pong at 60, #593 the erase back);
 *                  13-12-2026 (0.8.1: a doc comment for every public name, #44);
 *                  12-12-2026 (#720: the rotation map; #716 setFrameSync, #719 drawSpriteRotated, #717 line scroll and mosaic, #718 blend, windows and the back gradient, #721 drawSpriteBlend); 08-12-2026 (#46 the console runs the Pong at 30, the clear by polygon;
 *                  02-12: #379, #385, #406, #423 60 on the native)
 *    Author:       Sebastian Toyos
 *
 *    A program that takes it with LIBRARIES game2d (saturn_add_disc, which adds liblayer2d) and draws a ball the pad
 *    moves:
 *
 *        #include <game2d.h>
 *
 *        void
 *        main(void)
 *        {
 *            int x = GAME_WIDTH / 2;
 *
 *            initGame();
 *            while (true) {
 *                if (isButtonDown(BUTTON_RIGHT)) {
 *                    x++;
 *                }
 *                clearBackground(COLOR_BLACK);
 *                drawCircle(x, GAME_HEIGHT / 2, 10, COLOR_WHITE);
 *                drawText("PRESS RIGHT", 8, 8, COLOR_YELLOW);
 *                endFrame();
 *            }
 *        }
 *
 *    The names are camelCase by decision (#46), unlike the rest of the SDK's C.
 *
 *    The screen is GAME_WIDTH x GAME_HEIGHT dots, (0, 0) the top left, x to the right and y down. A call draws over
 *    what the calls before it drew.
 *
 *    Each function says which chip it touches and what it costs. "Commands" are VDP1 commands: a frame holds
 *    GAME_COMMANDS_MAX of them. "Dots" are what the VDP1 fills. "Cycles" are the master SH-2's, with the code in
 *    the cache, measured on the native emulator (sdk/tests/game2d/cost.py) and rounded up to the next 100; "about
 *    100" is anything under that, where what is around a call weighs as much as it does.
 *    //? The console hasn't measured them.
 *
 *    What goes past a limit stops the program with an assert that names the call: more commands than the list holds
 *    (liblayer2d's "draw_list: more tables than the command table region holds"), no room in VDP1 VRAM, VDP2 VRAM,
 *    colour RAM or sound RAM, or more colours of text in a frame. Nothing is left out in silence but a sound that
 *    finds every slot taken by sounds that matter more (playSoundPriority). Something with no dot on the screen adds
 *    no command, as it would draw none. The asserts are libgame2d's own, so a program's Release build has them too
 *    (docs/decisions.md, #103).
 *
 *    With the middle layer (liblayer2d) and the low one (libjanus): the frame's list is liblayer2d's draw list,
 *    open between two endFrame calls, so a game adds its own commands with draw_list_sprite_add and
 *    draw_list_shape_add. This layer draws at depth GAME_DEPTH: a larger depth goes under everything it draws, a
 *    smaller one over it, and the same one in the order of the calls. What this layer's own calls don't set of the
 *    VDP2's registers (a colour offset, a window) is the game's, through liblayer2d or libjanus, and is shown with
 *    the frame: endFrame commits them. A game doesn't call draw_list_begin, draw_list_submit, vdp1_sync or
 *    vdp1_sync_render_set, as endFrame is their caller, nor plane_layer_set beside this layer's tile maps. The
 *    memories are shared through the same allocators (sprite_vram, scsp.h's sound RAM), but for what each part of
 *    this header says it takes.
 *
 *    What a game keeps when the power goes, a high score or its progress, goes to the console's backup memory
 *    through libjanus's save.h, beside this layer: no chip a game draws or sounds with is touched (#858). save_init
 *    once after initGame, save_read before the first frame, save_write when there is something new, which takes the
 *    CPU for several frames, so between two scenes and not in play:
 *
 *        #include <save.h>
 *
 *        static save_work_t save_work; // the BIOS library's memory: a static, it stays its own
 *        static uint32_t high_score;
 *
 *        save_init(&save_work);
 *        if (save_read(SAVE_DEVICE_INTERNAL, "MYGAME_HI", &high_score, sizeof(high_score), NULL) != SAVE_OK) {
 *            high_score = 0; // none yet, or a memory nobody formatted
 *        }
 *        ...
 *        if (score > high_score) {
 *            high_score = score;
 *            save_write(SAVE_DEVICE_INTERNAL, "MYGAME_HI", "HIGH SCORE", BUP_LANG_ENGLISH, &high_score,
 *                sizeof(high_score), true);
 *        }
 *
 *    A game that can't save goes on: save_write's status says why (save.h), and save_status_string its words.
 *
 *    With libmeter (perf_meter.h, LIBRARIES game2d meter): its text on dbgio takes NBG3, the fourth tile map's
 *    plane, and dbgio's 16 colours, colour RAM's entries 2032 to 2047, the last of the fourth 256-colour sprite
 *    palette's. So a game with the meter on dbgio has up to three tile maps and three sprites of 256 colours, and
 *    each order stops on an assert that says why (#406):
 *    - the meter first: the fourth loadTileMap stops on liblayer2d's "plane_banks: NBG3 is asked for, and it is
 *      dbgio's while dbgio is started", and the fourth 256-colour loadSprite on "loadSprite: a fourth palette of 256
 *      colours, whose entries 2032 to 2047 are dbgio's colours (the meter's text)";
 *    - the maps and sprites first: perf_meter_init stops on dbgio's "dbgio: NBG3 is one of the program's screens,
 *      and dbgio's text needs it" after a fourth map, and the next endFrame on "endFrame: dbgio's text (the meter's)
 *      started, and its colours are the fourth 256-colour palette's entries 2032 to 2047" after a fourth palette.
 *    PERF_METER_OUTPUT_PROGRAM takes neither: the game draws perf_meter_row_get's rows itself, drawText among ways.
 */

/**
 * @file
 * @brief libgame2d, the high-level layer (#46): a game talks about the game, not the chips. One call draws a thing, in
 * immediate mode: each draw call adds commands to the frame's VDP1 list, and endFrame closes the list, changes the
 * frame buffers and reads the pads. It stands on liblayer2d and libjanus, and a game can call those too (below).
 */

#ifndef _GAME2D_H_
#define _GAME2D_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/*
 * The screen and the limits.
 */

/// The screen's dots: 320 x 224, not interlaced, on NTSC and on PAL.
#define GAME_WIDTH			320
/** The screen's dots: 320 x 224, not interlaced, on NTSC and on PAL. */
#define GAME_HEIGHT			224

/// The VDP1 commands a frame holds, with Janus's partitions (vdp1/vram.h: 2048 tables and the one it keeps): the
/// list's preamble, the polygon that clears and its end aren't the game's.
#define GAME_COMMANDS_MAX		2044

/// The depth of everything this layer draws in liblayer2d's draw list.
#define GAME_DEPTH			0x8000

/// The largest circle drawCircle takes.
#define GAME_RADIUS_MAX			1023

/// The colours drawText takes in a frame. Each one is a lookup table of VDP1 VRAM, 32 bytes.
#define GAME_TEXT_COLORS_MAX		16

/// The sprites of 256 colours (sprite8) loaded at once: each takes 256 entries of colour RAM.
#define GAME_SPRITE_PALETTES_MAX	4
/** The number of entries in colour RAM a 256-colour sprite palette takes. */
#define GAME_SPRITE_PALETTE_SIZE	256

/// The players: an input device each, up to a 6-player multitap on both ports.
#define GAME_PLAYERS_MAX		12

/// The SCSP's slots (ST-077-R2, p. 25): the sounds that play at once, less the voices of the loaded music.
#define GAME_SOUND_SLOTS		32
/// The priority of the sounds playSound and playSoundEx play. A greater one matters more, a negative one less.
#define GAME_SOUND_PRIORITY		0
/// A sound's loudest volume, and its furthest pan to a side.
#define GAME_VOLUME_MAX			255
/** A sound's furthest pan to a side. */
#define GAME_PAN_MAX			15

/// The tile maps loaded at once: the VDP2's four scroll planes, NBG0 to NBG3.
#define GAME_TILE_MAPS_MAX		4

/*
 * Colours.
 */

/// A colour: the VDP1's and VDP2's RGB word, red in bits 4-0, green 9-5, blue 14-10, and bit 15, which the VDP1
/// wants set on an RGB word (ST-013-R3, 6.3, p. 91).
typedef unsigned short Color;

/** The bit (bit 15) that the VDP1 wants set on an RGB word. */
#define COLOR_OPAQUE			0x8000

/// A colour from its channels, 0 to 31 each.
#define COLOR_RGB(red, green, blue)                                                                        \
	((Color)(COLOR_OPAQUE | (((blue) & 0x1F) << 10) | (((green) & 0x1F) << 5) | ((red) & 0x1F)))

/** Black: red 0, green 0, blue 0. */
#define COLOR_BLACK			COLOR_RGB(0, 0, 0)
/** Gray: red 16, green 16, blue 16. */
#define COLOR_GRAY			COLOR_RGB(16, 16, 16)
/** White: red 31, green 31, blue 31. */
#define COLOR_WHITE			COLOR_RGB(31, 31, 31)
/** Red: red 31, green 0, blue 0. */
#define COLOR_RED			COLOR_RGB(31, 0, 0)
/** Orange: red 31, green 16, blue 0. */
#define COLOR_ORANGE			COLOR_RGB(31, 16, 0)
/** Yellow: red 31, green 31, blue 0. */
#define COLOR_YELLOW			COLOR_RGB(31, 31, 0)
/** Green: red 0, green 31, blue 0. */
#define COLOR_GREEN			COLOR_RGB(0, 31, 0)
/** Cyan: red 0, green 31, blue 31. */
#define COLOR_CYAN			COLOR_RGB(0, 31, 31)
/** Blue: red 0, green 0, blue 31. */
#define COLOR_BLUE			COLOR_RGB(0, 0, 31)
/** Magenta: red 31, green 0, blue 31. */
#define COLOR_MAGENTA			COLOR_RGB(31, 0, 31)

/*
 * The frame.
 */

/**
 * Starts the layer: the first call of the program, once.
 *
 * Sets the 320 x 224 display, colour RAM mode 1 (2048 colours), RGB sprites beside palette ones, a black
 * background, the sprites' VDP1 VRAM and the frame's list (liblayer2d), the pads (input.h) and the built-in font,
 * and opens the first frame. Both chips' registers, VDP1 VRAM (3,552 bytes for the font and the text's colours) and
 * about 108 KB of work RAM, most of it liblayer2d's: the list's tables and their order, and a count for each 32
 * bytes of VDP1 VRAM. 8 KB more while it runs.
 *
 * Cost: up to three fields; once.
 *
 * See the example at this file's start.
 *
 * ### Example
 * @code{.c}
 * int main(void)
 * {
 * 	initGame();
 * 	for (;;) {
 * 		// update and draw
 * 		endFrame();
 * 	}
 * }
 * @endcode
 */
extern void initGame(void);

/**
 * Ends the frame: shows what the calls since the last one drew, reads the pads and opens the next frame.
 *
 * Closes the VDP1 list and puts it in VDP1 VRAM (SCU DMA), waits for the VDP1 to draw it and for the next vertical
 * blank, where the frame buffers change and the VDP2 takes its registers (the background, the tile maps) in the same
 * one, and reads the input layer's devices. The VDP1 draws while this call waits, not while the game runs: a frame
 * takes the fields the game's code and the VDP1's drawing need one after the other, and it is shown whole, never
 * cut. With both in a field, the game runs at 60 frames a second (50 on PAL), and the pads are read every field (#423).
 * The console makes the change at VBLANK-OUT, within a line, for a change asked anywhere in the blank before it
 * (sdk/tests/vdp1_change, SD folder 1-604 vdp1change, 10-12-2026). It ran the Pong at 30 frames a second, two fields
 * a frame (08-12-2026, SD folder P-46 pong 904837a: the ball's 4-dot steps 29.6 to 29.9 times a second), because
 * Janus read CEF at the VBLANK-OUT interrupt, before that change, and kept the sync a field more (#604); it reads it
 * past the change's line since, and the console runs the Pong at 60 (12-12-2026, SD folder 4-604 pong 8392bc8: the
 * ball crosses at 232 to 234 dots a second, 58 to 59 steps of 4 dots; fields.c, 600 frames of one field of 600).
 *
 * The frame buffer is cleared by the VDP1's erase in the blank, over the rows it has time for (Janus's
 * vdp1_sync_erase_rows_get(), #924: 0 to 178 on NTSC, every row on PAL), and a polygon over the 45 lines under them on
 * NTSC, the list's first command (frame.c). From be16aabb to #593 it was a polygon over the whole screen, no erase:
 * with Janus's VBE kept over a blank with no change, the console erased the frame buffer on the screen (#46).
 *
 * Cost: the wait; a command and 14,400 dots for the polygon on NTSC; a read of work RAM a command.
 *
 * See the example at this file's start.
 *
 * ### Example
 * @code{.c}
 * clearBackground(COLOR_BLACK);
 * drawCircle(GAME_WIDTH / 2, GAME_HEIGHT / 2, 10, COLOR_WHITE);
 * endFrame();
 * @endcode
 */
extern void endFrame(void);

/// How endFrame shows a frame (setFrameSync).
typedef enum FrameSync {
	/// The frame shown whole when the VDP1 has drawn it, however many fields that takes (initGame's).
	FRAME_SYNC_LIST,
	/// One frame a field: the VDP1's 1-cycle mode.
	FRAME_SYNC_FIELD
} FrameSync;

/**
 * Chooses how endFrame shows the frames, from the next endFrame on.
 *
 * FRAME_SYNC_LIST, initGame's: the frame is shown whole when the VDP1 has drawn it, however many fields that takes. It
 * runs at 60 on the console since #604 (endFrame's).
 *
 * FRAME_SYNC_FIELD: the VDP1's 1-cycle mode (FBCR FCM 0 FCT 0, VDP1 User's Manual ST-013-R3, 4.2, p. 38). It changes
 * the frame buffers by itself every field, and erases the one on the screen while it is shown (Table 4.3 (a), p. 41),
 * so no write of the program's has to reach a blank in time. A frame's list is drawn in the field after its endFrame
 * and shown in the one after that. The VDP2's registers of that frame are committed at the VBLANK-IN before that
 * field, from a copy endFrame keeps, so the tile maps and the background change with the sprites, and
 * setTileMapLineScroll's tables are written in that blank with them. The tiles a scroll brings into a map are
 * written into VRAM when drawTileMap is called, a field ahead of the registers, outside the window on the screen.
 *
 * What a list doesn't draw in its field is cut, and a game in this mode keeps each frame inside one field. A frame
 * whose code takes longer is shown a field later, and the field between shows the frame before (the VDP1 draws the
 * same list again). endFrame writes the next list only once the VDP1 has ended the one before (EDSR CEF, 4.6, p.
 * 52).
 * //? The console hasn't run it (#716); the native shows one field a frame (sdk/tests/game2d/sync.py).
 *
 * Takes the VDP1's environment (the erase's area and colour), its sync mode and the render callback. Call it
 * between frames, not inside a scene's draw.
 *
 * Cost: up to two fields, once.
 *
 * ### Example
 * @code{.c}
 * initGame(); setFrameSync(FRAME_SYNC_FIELD);
 * @endcode
 *
 * @param sync FRAME_SYNC_LIST or FRAME_SYNC_FIELD; the mode from the next endFrame on.
 */
extern void setFrameSync(FrameSync sync);

/**
 * The frames ended since initGame: 0 in the first one.
 *
 * Returns the count; it wraps after 2^32 frames (over two years). No chip.
 *
 * Cost: a read of work RAM.
 *
 * ### Example
 * @code{.c}
 * if ((getFrameCount() / 30) % 2 == 0) { drawText("PRESS START", 116, 160, COLOR_WHITE); }
 * @endcode
 *
 * @return The frames ended since initGame: 0 in the first one.
 */
extern unsigned int getFrameCount(void);

/**
 * The colour behind everything, from this frame on.
 *
 * color: the colour. Nothing else has to be cleared: endFrame clears what was drawn. The VDP2's back screen, so it
 * shows where no sprite, shape or tile map is, and a frame that never calls it keeps the last one's; the last call
 * of a frame is the one that shows, and it changes with the frame. Takes the last two words of VDP2 VRAM's bank B1
 * (0x7FFFC and 0x7FFFE).
 *
 * Cost: no command and no dots; a write to VDP2 VRAM when the colour changes.
 *
 * ### Example
 * @code{.c}
 * clearBackground(COLOR_RGB(4, 8, 16));
 * @endcode
 *
 * @param color The colour behind everything, from this frame on.
 */
extern void clearBackground(Color color);

/**
 * A colour a line behind everything, from top to bottom, from this frame on: a sky, a sea, a dusk (#718).
 *
 * top, bottom: the first and the last line's colours; line y's red, green and blue are top's plus (bottom's - top's)
 * * y / (GAME_HEIGHT - 1), truncated toward 0 (liblayer2d's back_gradient_fill). The VDP2's back screen in its line
 * mode (BKCLMD, ST-058-R2 7.2, p. 175). It stays until clearBackground is called; the last call of a frame shows.
 * The table goes into VRAM libgame2d keeps (the first call places the tile maps around it), in the vertical blank
 * where the frame's registers are committed.
 *
 * Cost: GAME_HEIGHT colours written into VRAM in the blank each frame, and worked out in endFrame when they aren't
 * the frame before's, about 6,300 cycles (measured apart from cost.py, #929).
 *
 * ### Example
 * @code{.c}
 * clearBackgroundGradient(COLOR_RGB(0, 0, 8), COLOR_RGB(24, 16, 0));
 * @endcode
 *
 * @param top The colour of the first line.
 * @param bottom The colour of the last line.
 */
extern void clearBackgroundGradient(Color top, Color bottom);

/*
 * The camera.
 */

/// Where the camera is: the point of the world at the screen's top left.
typedef struct Camera {
	/** The camera's x: the world's x at the screen's left. */
	int x;
	/** The camera's y: the world's y at the screen's top. */
	int y;
} Camera;

/**
 * Draws what follows as the camera sees it, until endCamera.
 *
 * camera: where it is. Every draw call after it takes its places in the world, and what the camera doesn't see adds
 * no command; after endCamera they are the screen's again (a score, a menu). A second camera in the same frame, at
 * another place, makes another layer move at its own pace: half the player's camera is a parallax. An assert
 * stops a camera begun twice, or left on at endFrame. No chip: the CPU moves the places.
 *
 * Cost: two subtractions a draw call.
 *
 * ### Example
 * @code{.c}
 * extern TileMap level_layer; // the program's own, loaded before
 * extern Sprite hero; // the program's own, loaded before
 * Camera camera = { .x = 0, .y = 0 };
 * int x = 0, y = 0;
 * beginCamera(camera); drawTileMap(level_layer, 0, 0); drawSprite(hero, x, y); endCamera();
 * @endcode
 *
 * @param camera Where the camera is: the world point at the screen's top left.
 */
extern void beginCamera(Camera camera);

/**
 * Back to the screen's places after beginCamera.
 *
 * Cost: a write to work RAM. No chip.
 *
 * See beginCamera's example.
 *
 * ### Example
 * @code{.c}
 * Camera camera = { .x = 100, .y = 50 };
 * beginCamera(camera);
 * drawRectangle(120, 80, 16, 16, COLOR_RED);	// a world place: on the screen at (20, 30)
 * endCamera();
 * drawText("SCORE", 8, 8, COLOR_WHITE);	// a screen place again
 * @endcode
 */
extern void endCamera(void);

/*
 * Shapes.
 */

/**
 * A filled rectangle.
 *
 * (x, y): its top-left dot. width, height: its size in dots, 0 or more; with a 0 it draws nothing. color: its
 * colour. Exactly width x height dots: a VDP1 polygon with its corners on the rectangle's corner dots, cut to the
 * screen, so it can be larger.
 *
 * Cost: 1 command, width x height dots on the screen and about 200 cycles.
 *
 * ### Example
 * @code{.c}
 * drawRectangle(10, 10, 100, 50, COLOR_RED);
 * @endcode
 *
 * @param x The x of the rectangle's top-left dot.
 * @param y The y of the rectangle's top-left dot.
 * @param width The rectangle's width in dots, 0 or more; with a 0 it draws nothing.
 * @param height The rectangle's height in dots, 0 or more; with a 0 it draws nothing.
 * @param color The rectangle's colour.
 */
extern void drawRectangle(int x, int y, int width, int height, Color color);

/**
 * A line of one dot.
 *
 * (x0, y0), (x1, y1): its ends, both drawn. color: its colour. A VDP1 line. Level, upright and diagonal lines are
 * exact. On any other slope the two ends are exact, and between them the line has one dot for each step of its
 * longer side, at most one dot off the straight line:
 * //? which of the two nearest dots each step takes is the VDP1's own stepping, which the manual doesn't give
 * (ST-013-R3, 7.9, p. 130). The screen cuts what is past it; an end outside -1024..1023 on the screen stops the
 * program unless the whole line is past one side of the screen.
 *
 * Cost: 1 command, a dot for each step of its longer side (those past the screen too) and about 200 cycles.
 *
 * ### Example
 * @code{.c}
 * drawLine(0, 0, GAME_WIDTH - 1, GAME_HEIGHT - 1, COLOR_WHITE);
 * @endcode
 *
 * @param x0 The x of the first end.
 * @param y0 The y of the first end.
 * @param x1 The x of the second end.
 * @param y1 The y of the second end.
 * @param color The line's colour.
 */
extern void drawLine(int x0, int y0, int x1, int y1, Color color);

/**
 * A filled triangle.
 *
 * (x0, y0), (x1, y1), (x2, y2): its corners, all three drawn, in any order. color: its colour. A VDP1 polygon, which
 * has four corners, with the last two at one point. Its edges are lines of the VDP1's, drawn with its inside
 * (ST-013-R3, 7.7, p. 126), so on a slope a dot may be off the straight line: a dot and a half at most, as the VDP1
 * fills beside a slanted line so that the inside has no holes (1.3, p. 9). The screen cuts what is past it; a corner
 * outside -1024..1023 on the screen stops the program unless the whole triangle is past one side of the screen.
 *
 * Cost: 1 command and about 400 cycles. The VDP1 writes more dots than
 * the triangle has: it fills a polygon with lines from one side to the opposite one, and here those meet in a corner,
 * so the dots near it are written again and again.
 *
 * ### Example
 * @code{.c}
 * drawTriangle(160, 100, 150, 120, 170, 120, COLOR_GREEN); // a ship's nose
 * @endcode
 *
 * @param x0 The x of the first corner.
 * @param y0 The y of the first corner.
 * @param x1 The x of the second corner.
 * @param y1 The y of the second corner.
 * @param x2 The x of the third corner.
 * @param y2 The y of the third corner.
 * @param color The triangle's colour.
 */
extern void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color color);

/**
 * A filled quadrangle.
 *
 * (x0, y0) to (x3, y3): its corners in the order they are joined, going round it either way; in another order its
 * sides cross and it is drawn as a bow tie. color: its colour. A VDP1 polygon: its edges, the screen's cut and the
 * corners' range are drawTriangle's. drawRectangle is for a box with level and upright sides, exact and larger than
 * the screen if it has to be.
 *
 * Cost: drawTriangle's; the VDP1 writes a dot more than once where the sides aren't parallel.
 *
 * ### Example
 * @code{.c}
 * drawQuad(160, 92, 180, 112, 160, 132, 140, 112, COLOR_YELLOW); // a diamond
 * @endcode
 *
 * @param x0 The x of the first corner.
 * @param y0 The y of the first corner.
 * @param x1 The x of the second corner.
 * @param y1 The y of the second corner.
 * @param x2 The x of the third corner.
 * @param y2 The y of the third corner.
 * @param x3 The x of the fourth corner.
 * @param y3 The y of the fourth corner.
 * @param color The quadrangle's colour.
 */
extern void drawQuad(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, Color color);

/**
 * A filled circle.
 *
 * (x, y): its centre's dot. radius: 0 (one dot) to GAME_RADIUS_MAX; it is 2 x radius + 1 dots across. color: its
 * colour. The dots at (dx, dy) from the centre with dx^2 + dy^2 <= radius^2 + radius, exactly, and each once.
 *
 * The VDP1 draws no circles, only quadrangles and lines. The rows of the same width are one box: the middle's, and
 * one above and one below for every other width, each a VDP1 polygon with level and upright edges. No edge is
 * slanted, so no dot depends on how the VDP1 steps one, and the shape is the same on every console. A polygon of
 * slanted sides would take fewer commands and leave its edge to that stepping.
 *
 * Cost, when all of it is on the screen:
 *
 *     radius          0      4      8     16      30      64     111
 *     commands        1      5      9     19      35      75     131
 *     dots            1     69    225    861   2,933  13,085  39,061
 *     cycles        300  1,000  1,700  3,300   5,900  12,500  21,800
 *
 * A radius r takes about 1.17 x r commands; the boxes off the screen take none.
 *
 * ### Example
 * @code{.c}
 * drawCircle(160, 112, 30, COLOR_BLUE);
 * @endcode
 *
 * @param x The x of the centre's dot.
 * @param y The y of the centre's dot.
 * @param radius 0 (one dot) to GAME_RADIUS_MAX.
 * @param color The circle's colour.
 */
extern void drawCircle(int x, int y, int radius, Color color);

/*
 * Text.
 */

// A game's own font, as loadFont left it. The fields are the layer's.
struct text_font;
struct game2d_font_cache;
/** A game's own font, as loadFont left it, with the layer's state for drawing text in it. */
typedef struct Font {
	/** The font data loadFont was given, kept as-is for the duration. */
	const struct text_font *font;
	/** The VDP1 VRAM offset of the font's glyphs. */
	uint32_t glyphs;
	/** The VDP1 VRAM offset of the font's colour lookup table. */
	uint32_t colors;
	/** Dots between two glyphs, as loadFont received it. */
	uint8_t spacing;
	/** The glyphs of a font from loadFontCache, or NULL for one from loadFont. */
	struct game2d_font_cache *cache;
} Font;

/**
 * Text in the built-in font, in any colour.
 *
 * text: a string; '\n' goes to the next line, back to x. (x, y): the first character's top-left dot. color: the
 * letters' colour; what is around them shows what is under. Each character is 8 x 8 dots, the font dbgio writes with
 * (libjanus, kernel/dbgio/font), and only ASCII's printable ones (0x20 to 0x7E) have a glyph: any other draws a
 * '?'. A font of the game's own has other letters and colours (loadFont). A VDP1 sprite a character, with a lookup
 * table for each colour (GAME_TEXT_COLORS_MAX in a frame, 32 bytes of VDP1 VRAM each).
 *
 * The screen cuts the text glyph by glyph: a character with a dot of its 8 x 8 box on the screen takes a command,
 * the spaces too, and one wholly off it takes none. So a string can start or end anywhere an int reaches, with or
 * without a camera, and run past the VDP1's -1024..1023 (#373): only what is on the screen goes to the list.
 *
 * Cost: 1 command, 64 dots and about 300 cycles a character on the screen (2,125 for 10 on the native, from 7,884
 * before #929). One off it adds no command: about 100 cycles left of the screen, and as many
 * right of it, where the rest of its line is skipped to its '\n', and none below it, where the text ends. A line above
 * the screen is skipped as one right of it is (not measured). The first time in a frame a new colour is used, 16
 * writes to VDP1 VRAM.
 *
 * ### Example
 * @code{.c}
 * drawText("PRESS START", 100, 200, COLOR_WHITE);
 * @endcode
 *
 * @param text The string to draw; '\n' goes to the next line, back to x.
 * @param x The x of the first character's top-left dot.
 * @param y The y of the first character's top-left dot.
 * @param color The letters' colour; what is around them shows what is under.
 */
extern void drawText(const char *text, int x, int y, Color color);

/**
 * The width of text drawText would draw, in dots: its longest line's.
 *
 * text: a string. Returns 8 dots a character. No chip.
 *
 * Cost: about 100 cycles a character.
 *
 * ### Example
 * @code{.c}
 * const char *text = "PRESS START";
 * drawText(text, (GAME_WIDTH - measureText(text)) / 2, 100, COLOR_WHITE);
 * @endcode
 *
 * @param text The string to measure.
 * @return The width of its longest line in dots, 8 dots a character.
 */
extern int measureText(const char *text);

/**
 * Loads a font of the game's own.
 *
 * font: what liblayer2d's TEXT_FONT makes of satasset's font format (saturn_add_asset's FORMAT font), which stays
 * where it is while the font is used. palette: its 16 colours (\<symbol\>_palette). spacing: dots between two glyphs
 * of a font with widths. Returns the font. Puts its glyphs and its colours in VDP1 VRAM, and an assert stops one
 * that doesn't fit: loadFontCache is for those.
 *
 * Cost: a write of 32 bits to VDP1 VRAM for each 4 bytes, at load. VDP1 VRAM: its glyphs and 32 bytes.
 *
 * ### Example
 * @code{.c}
 * #include <text.h>
 * #include "letters.h"
 * static const text_font_t letters_font = TEXT_FONT(letters, LETTERS, letters_widths);
 * static Font font;
 * void startTitle(void) { font = loadFont(&letters_font, letters_palette, 1); }
 * @endcode
 *
 * @param font The font data, as TEXT_FONT makes it; it stays where it is while the font is used.
 * @param palette The font's 16 colours.
 * @param spacing Dots between two glyphs of a font with widths, 0 to 255.
 * @return The loaded font, with its VDP1 VRAM offsets.
 */
extern Font loadFont(const struct text_font *font, const uint16_t *palette, int spacing);

/**
 * Loads a font too large for VDP1 VRAM, or for the part of it the sprites leave (#1009): a Japanese one.
 *
 * font, palette, spacing: loadFont's. characters: how many different ones a frame's text may use, spaces aside; more
 * stop the program with an assert in drawTextFont. A screen of 16x16 ones has at most 280, and the strings of a build
 * can be checked against it (saturn_add_asset's FORMAT font CACHE makes \<SYMBOL\>_CACHE_GLYPHS, and FORMAT strings
 * CACHE refuses the string that needs more, by its name). Returns a font to draw with drawTextFont and free with
 * unloadFont, as loadFont's. The glyphs stay in the program's memory, and each is copied to VDP1 VRAM when a string
 * first draws it, in the place of the one drawn longest ago (liblayer2d's text_cache.h).
 *
 * Cost: at load, 8 writes to VDP1 VRAM. VDP1 VRAM: characters times the glyph's bytes (128 for 16x16) and 32 bytes. Work
 * RAM: 44 bytes a character from malloc.
 *
 * ### Example
 * @code{.c}
 * #include <text.h>
 * #include "letters.h"
 * static const text_font_t letters_font = TEXT_FONT(letters, LETTERS, letters_widths);
 * static Font font;
 * void startStory(void) { font = loadFontCache(&letters_font, letters_palette, 0, 240); }
 * void drawStory(const char *page) { drawTextFont(font, page, 16, 16); }
 * @endcode
 *
 * @param font The font data, as TEXT_FONT makes it; it stays where it is while the font is used.
 * @param palette The font's 16 colours.
 * @param spacing Dots between two glyphs of a font with widths, 0 to 255.
 * @param characters The different characters a frame's text may use, at least 1.
 * @return The loaded font.
 */
extern Font loadFontCache(const struct text_font *font, const uint16_t *palette, int spacing, int characters);

/**
 * Frees a font's VDP1 VRAM.
 *
 * font: from loadFont or loadFontCache; an assert stops one that isn't loaded. It isn't used again, nor in a frame
 * that already drew with it: call it before the frame's first draw.
 *
 * Cost: none worth counting.
 *
 * ### Example
 * @code{.c}
 * extern Font font; // the program's own, loaded before
 * unloadFont(font);
 * @endcode
 *
 * @param font The font from loadFont, not used again nor in a frame that already drew with it.
 */
extern void unloadFont(Font font);

/**
 * Text in a game's own font, in the font's own colours.
 *
 * font: from loadFont or loadFontCache. text: a UTF-8 string, as drawText's; a character the font lacks draws its '?',
 * or nothing when it has none. (x, y): the first glyph's top-left dot. A VDP1 sprite a glyph (liblayer2d's text.h).
 * The screen cuts it as drawText's, by the glyph's whole box (the font's glyph width and height, not its width in the
 * text).
 *
 * Cost: 1 command, the glyph's dots and about 300 cycles a character on the screen, and off it as drawText's; a
 * font with widths searches each glyph left of the screen too, for its width.
 * //? cost.py measures drawText only.
 *
 * With a font from loadFontCache a character costs about 650 cycles on the native (134,000 for a page of 208), and one
 * that isn't in VDP1 VRAM is copied there first: a page of new ones takes two fields, and is shown whole.
 *
 * Returns true when the text was drawn, and it always is but for one case: in FRAME_SYNC_FIELD, where the VDP1 draws
 * the frame before while the game draws this one, the characters of both must fit in a loadFontCache's. When they
 * don't, nothing of the text is drawn and it returns false; the same text the next frame is.
 *
 * ### Example
 * @code{.c}
 * extern Font font; // the program's own, loaded before
 * extern const char *const game_text[2][1]; // the program's own, its strings by language
 * enum { GAME_TEXT_STR_TITLE };
 * int language = 0;
 * drawTextFont(font, game_text[language][GAME_TEXT_STR_TITLE], 16, 16);
 * @endcode
 *
 * @param font The font from loadFont.
 * @param text The UTF-8 string; a character the font lacks draws its '?', or nothing when it has none.
 * @param x The x of the first glyph's top-left dot.
 * @param y The y of the first glyph's top-left dot.
 * @return true, or false when the frame before's characters hold the room (FRAME_SYNC_FIELD with loadFontCache).
 */
extern bool drawTextFont(Font font, const char *text, int x, int y);

/*
 * Sprites.
 */

/// A sprite sheet satasset converted (saturn_add_asset's FORMAT sprite4, sprite8 or sprite16 with FRAME \<w\>x\<h\>).
typedef struct SpriteAsset {
	/** Pointer to the sheet's pixel data. */
	const void *data;
	/** Pointer to the sheet's palette; 0 for a 32768-colour (sprite16) sheet. */
	const uint16_t *palette;
	/** Size of one frame in bytes. */
	uint32_t frameSize;
	/** Width of one frame in dots, a multiple of 8 as satasset pads the right with transparent dots. */
	uint16_t frameWidth;
	/** Height of one frame in dots. */
	uint16_t frameHeight;
	/** Number of frames in the sheet. */
	uint16_t frames;
	/** Bits per dot: 4, 8 or 16. */
	uint8_t bpp;
} SpriteAsset;

/// The asset of the sheet satasset wrote as \<symbol\>: SPRITE_ASSET(car, CAR) for 16 and 256 colours (sprite4,
/// sprite8), SPRITE_ASSET_RGB(car, CAR) for 32768 (sprite16).
#define SPRITE_ASSET(symbol, SYMBOL)                                                                       \
	{ .data = (symbol), .palette = symbol##_palette, .frameSize = SYMBOL##_FRAME_SIZE,                 \
	  .frameWidth = SYMBOL##_FRAME_WIDTH, .frameHeight = SYMBOL##_FRAME_HEIGHT,                        \
	  .frames = SYMBOL##_FRAMES, .bpp = SYMBOL##_BPP }
/**
 * Initialises a SpriteAsset for a 32768-colour sheet (satasset's sprite16 format); palette is 0 because the dots carry
 * their own colours.
 */
#define SPRITE_ASSET_RGB(symbol, SYMBOL)                                                                   \
	{ .data = (symbol), .palette = 0, .frameSize = SYMBOL##_FRAME_SIZE,                                \
	  .frameWidth = SYMBOL##_FRAME_WIDTH, .frameHeight = SYMBOL##_FRAME_HEIGHT,                        \
	  .frames = SYMBOL##_FRAMES, .bpp = SYMBOL##_BPP }

/// A loaded sprite. width, height and frames are the game's to read; the rest is the layer's. The width is a multiple
/// of 8, as satasset pads a frame on the right with dots that show nothing.
typedef struct Sprite {
	/** The VDP1 VRAM offset of the sprite's frame data. */
	uint32_t chars;
	/**
	 * The sprite's colour lookup table, or 0 when its dots are the colours: 16 colours in VDP1 VRAM (32 bytes) for
	 * a 16-colour sheet, 256 in colour RAM (entries 1024 to 2047 are the sprites') for a 256-colour one.
	 */
	uint32_t palette;
	/** Size of one frame in bytes. */
	uint32_t frameSize;
	/** Width of one frame in dots, a multiple of 8. */
	short width;
	/** Height of one frame in dots. */
	short height;
	/** Number of frames in the sprite. */
	short frames;
	/** Bits per dot: 4, 8 or 16. */
	short bpp;
} Sprite;

/// How a sprite is turned over.
typedef enum Flip {
	/** No flip; the frame is drawn as it is stored. */
	FLIP_NONE,
	/** The frame is turned over left to right inside the same box. */
	FLIP_HORIZONTAL,
	/** The frame is turned over top to bottom inside the same box. */
	FLIP_VERTICAL,
	/** The frame is turned over both ways inside the same box. */
	FLIP_BOTH
} Flip;

/**
 * Loads a sprite sheet.
 *
 * asset: the sheet; its data isn't read after this call. Returns the sprite. Its frames go to VDP1 VRAM; its
 * colours, 16 in a lookup table of VDP1 VRAM (32 bytes), 256 in colour RAM (entries 1024 to 2047 are the sprites',
 * GAME_SPRITE_PALETTES_MAX of them), or none when its dots are the colours. An assert stops one that doesn't fit:
 * there are 442,336 bytes of VDP1 VRAM for frames, less the font.
 *
 * Cost: a write of 32 bits to VDP1 VRAM for each 4 bytes, at load.
 *
 * ### Example
 * @code{.c}
 * #include "car.h"
 * static const SpriteAsset car_asset = SPRITE_ASSET(car, CAR);
 * static Sprite car_sprite;
 * void startRace(void) { car_sprite = loadSprite(&car_asset); }
 * @endcode
 *
 * @param asset The sheet; its data isn't read after this call.
 * @return The loaded sprite, with its VDP1 VRAM offset and its colours.
 */
extern Sprite loadSprite(const SpriteAsset *asset);

/**
 * Frees a sprite's VDP1 VRAM and its colours.
 *
 * sprite: from loadSprite; an assert stops one that isn't loaded. It isn't used again, nor in a frame that already
 * drew it: call it before the frame's first draw.
 *
 * Cost: none worth counting.
 *
 * ### Example
 * @code{.c}
 * extern Sprite boss; // the program's own, loaded before
 * unloadSprite(boss);
 * @endcode
 *
 * @param sprite The sprite from loadSprite, not used again nor in a frame that already drew it.
 */
extern void unloadSprite(Sprite sprite);

/**
 * A sprite's first frame, at its size.
 *
 * sprite: from loadSprite. (x, y): its top-left dot. Its transparent dots show what is under. A VDP1 normal sprite,
 * exact to the dot.
 *
 * Cost: 1 command, width x height dots (the transparent ones too) and about 300 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Sprite car; // the program's own, loaded before
 * drawSprite(car, 160, 120);
 * @endcode
 *
 * @param sprite The sprite from loadSprite.
 * @param x The x of its top-left dot.
 * @param y The y of its top-left dot.
 */
extern void drawSprite(Sprite sprite, int x, int y);

/**
 * One of a sprite's frames, at its size, turned over or not.
 *
 * frame: 0 to sprite.frames - 1; an assert stops another. flip: how it is turned over, inside the same box. The rest
 * as drawSprite.
 *
 * Cost: drawSprite's.
 *
 * ### Example
 * @code{.c}
 * extern Sprite hero; // the program's own, loaded before
 * int x = 160, y = 120;
 * drawSpriteFrame(hero, 2, x, y, FLIP_HORIZONTAL);
 * @endcode
 *
 * @param sprite The sprite from loadSprite.
 * @param frame The frame to draw, 0 to sprite.frames - 1.
 * @param x The x of its top-left dot.
 * @param y The y of its top-left dot.
 * @param flip How the frame is turned over, inside the same box.
 */
extern void drawSpriteFrame(Sprite sprite, int frame, int x, int y, Flip flip);

/**
 * One of a sprite's frames at another size.
 *
 * (x, y): its top-left dot. width, height: the size it is drawn at, 0 (nothing) or more, so that its corners are
 * inside -1024..1023 on the screen. A VDP1 scaled sprite: the box is exactly width x height dots;
 * //? which dot of the frame each one shows is the VDP1's own stepping. Its rows on the native emulator aren't
 * checked against the manual (emu/src/vdp1, #165). The rest as drawSpriteFrame.
 *
 * Cost: 1 command, the larger of both sizes' dots, and about 300 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Sprite boss; // the program's own, loaded before
 * drawSpriteScaled(boss, 0, 100, 40, boss.width * 2, boss.height * 2, FLIP_NONE);
 * @endcode
 *
 * @param sprite The sprite from loadSprite.
 * @param frame The frame to draw, 0 to sprite.frames - 1.
 * @param x The x of its top-left dot.
 * @param y The y of its top-left dot.
 * @param width The width it is drawn at, 0 (nothing) or more.
 * @param height The height it is drawn at, 0 (nothing) or more.
 * @param flip How the frame is turned over, inside the same box.
 */
extern void drawSpriteScaled(Sprite sprite, int frame, int x, int y, int width, int height, Flip flip);

/// drawSpriteRotated's angle: GAME_TURN steps a whole turn (gamemath's angle_t, its sine table's 1024 a turn under the
/// top 10 bits), and its scale: GAME_SCALE_ONE the frame's own size.
#define GAME_TURN			65536
/** The frame's own size when drawing a rotated sprite; 2 * GAME_SCALE_ONE is twice as large. */
#define GAME_SCALE_ONE			256

/**
 * One of a sprite's frames turned and scaled about its centre (#719).
 *
 * (x, y): where the frame's centre dot is drawn, the dot (width - 1) / 2, (height - 1) / 2 of the frame (ST-013-R3,
 * Figure 6.1, p. 73: the centre zoom point, its fraction dropped). angle: clockwise on the screen, GAME_TURN a turn;
 * any int, taken modulo GAME_TURN. scale: GAME_SCALE_ONE is the frame's size, 2 * GAME_SCALE_ONE twice; 0 or less
 * stops on an assert. flip: as drawSpriteFrame's. A VDP1 distorted sprite whose four corners are liblayer2d's
 * sprite_turn's (sprite_turn.h: each corner exact, rounded once to the nearest dot); they must be inside
 * -1024..1023 on the screen, which the draw list checks. A frame whose turned box has no dot on the screen adds
 * no command.
 *
 * Cost: 1 command, the dots of the turned box, and about 800 cycles (722 at a scale up to 16 and a frame up to 512
 * dots a side, whose corners fit 32 bits; measured apart from cost.py, #929).
 *
 * ### Example
 * @code{.c}
 * extern Sprite mine; // the program's own, loaded before
 * int x = 160, y = 112;
 * drawSpriteRotated(mine, 0, x, y, (int)(getFrameCount() * 512), GAME_SCALE_ONE, FLIP_NONE);
 * @endcode
 *
 * @param sprite The sprite from loadSprite.
 * @param frame The frame to draw, 0 to sprite.frames - 1.
 * @param x The x of where the frame's centre dot is drawn.
 * @param y The y of where the frame's centre dot is drawn.
 * @param angle Clockwise on the screen, GAME_TURN a turn; any int, taken modulo GAME_TURN.
 * @param scale GAME_SCALE_ONE is the frame's size; 0 or less stops on an assert.
 * @param flip How the frame is turned over, inside the same box.
 */
extern void drawSpriteRotated(Sprite sprite, int frame, int x, int y, int angle, int scale, Flip flip);

/// The sprites' colour calculation ratio registers (CCRSA to CCRSD, ST-058-R2 p. 210): drawSpriteBlend's shares take
/// all but the first.
#define GAME_BLEND_RATIOS		8

/**
 * One of a sprite's frames blended with what is under it: an explosion's glow, a ghost, smoke (#721).
 *
 * share: the sprite's part of each dot's colour in 32nds, 0 to 31, the rest the colour of the tile map or the back
 * screen under it; the rest as drawSpriteFrame. A sheet of 256 colours (sprite8) only: an RGB dot (sprite4's and
 * sprite16's) carries no priority or ratio bits (ST-058-R2 Figure 9.2, p. 203), and an assert stops one. The VDP2's
 * colour calculation by the top image's ratio, top : second = (31 - n) : (n + 1) with n = 31 - share (pp. 240-244),
 * taken by these sprites alone: they have a priority number of their own, which no map has. Up to 7 shares a
 * frame (the ratio registers); an assert stops an eighth. A sprite under it is not blended with it: the VDP1 drew
 * over it in the frame buffer, and the VDP2 blends the frame buffer's dot with the screen under the sprites.
 * //? How the VDP2 rounds the blend isn't in the manual's table: a channel may be a level either way.
 *
 * Cost: drawSprite's, and about 300 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Sprite explosion; // the program's own, loaded before
 * int f = 0, x = 160, y = 112;
 * drawSpriteBlend(explosion, f, x, y, 16, FLIP_NONE);
 * @endcode
 *
 * @param sprite The sprite from loadSprite; a sheet of 256 colours (sprite8) only.
 * @param frame The frame to draw, 0 to sprite.frames - 1.
 * @param x The x of its top-left dot.
 * @param y The y of its top-left dot.
 * @param share The sprite's part of each dot's colour in 32nds, 0 to 31.
 * @param flip How the frame is turned over, inside the same box.
 */
extern void drawSpriteBlend(Sprite sprite, int frame, int x, int y, int share, Flip flip);

/*
 * Buttons.
 */

/// The Saturn pad's buttons, and what other devices have in their place (input.h): a Mega Drive pad's, a 3D Control
/// Pad's, a wheel's, a mouse's Start and a Stunner's trigger. Several together are BUTTON_A | BUTTON_C.
#define BUTTON_RIGHT			0x8000U
/** The D-pad left button. */
#define BUTTON_LEFT			0x4000U
/** The D-pad down button. */
#define BUTTON_DOWN			0x2000U
/** The D-pad up button. */
#define BUTTON_UP			0x1000U
/** The pad's Start button. */
#define BUTTON_START			0x0800U
/** The pad's A button. */
#define BUTTON_A			0x0400U
/** The pad's C button. */
#define BUTTON_C			0x0200U
/** The pad's B button. */
#define BUTTON_B			0x0100U
/** The pad's R button. */
#define BUTTON_R			0x0080U
/** The pad's X button. */
#define BUTTON_X			0x0040U
/** The pad's Y button. */
#define BUTTON_Y			0x0020U
/** The pad's Z button. */
#define BUTTON_Z			0x0010U
/** The pad's L button. */
#define BUTTON_L			0x0008U
/** The left button of the mouse. */
#define BUTTON_MOUSE_LEFT		0x00020000U
/** The right button of the mouse. */
#define BUTTON_MOUSE_RIGHT		0x00040000U
/** The middle button of the mouse. */
#define BUTTON_MOUSE_MIDDLE		0x00080000U
/** The trigger of a Stunner. */
#define BUTTON_TRIGGER			0x00100000U

/**
 * Whether player 1 holds a button down.
 *
 * buttons: a BUTTON_*, or several, when any of them will do. Returns whether one is down, as endFrame last read
 * them; false with no pad. Player 1 is the first device with buttons, port 1 first. The SMPC collects the pads at
 * every vertical blank (input.h, libjanus); axes, keyboards and the pointer's place are input.h's own calls.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * static int x = 0;
 * if (isButtonDown(BUTTON_A)) { x++; }
 * @endcode
 *
 * @param buttons A BUTTON_* or several, any of them will do.
 * @return true when one of the buttons is down as endFrame last read them, false with no pad.
 */
extern bool isButtonDown(unsigned int buttons);

/**
 * Whether player 1 has just pressed a button: down now, and not the frame before.
 *
 * buttons: as isButtonDown; several are one button, so one pressed while another is down isn't a press. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * static bool paused = false;
 * if (isButtonPressed(BUTTON_START)) { paused = !paused; }
 * @endcode
 *
 * @param buttons A BUTTON_* or several, any of them will do.
 * @return true when one of the buttons went down this frame.
 */
extern bool isButtonPressed(unsigned int buttons);

/**
 * Whether player 1 has just let go of a button: up now, and down the frame before.
 *
 * buttons: as isButtonPressed. A pad unplugged while a button is down lets go of nothing. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern void shoot(int charge); // the program's own
 * int charge = 1;
 * if (isButtonReleased(BUTTON_A)) { shoot(charge); }
 * @endcode
 *
 * @param buttons A BUTTON_* or several, any of them will do.
 * @return true when one of the buttons went up this frame.
 */
extern bool isButtonReleased(unsigned int buttons);

/**
 * isButtonDown of any player.
 *
 * player: 1 to GAME_PLAYERS_MAX, counting the devices with buttons, port 1's first and a multitap's in order; with
 * no device for it, false. No chip.
 *
 * Cost: about 100 cycles, and more for a later player.
 *
 * ### Example
 * @code{.c}
 * static int paddle2 = 112;
 * if (isPlayerButtonDown(2, BUTTON_UP)) { paddle2--; }
 * @endcode
 *
 * @param player 1 to GAME_PLAYERS_MAX, counting the devices with buttons, port 1's first.
 * @param buttons A BUTTON_* or several, any of them will do.
 * @return true when one of the buttons is down for that player, false with no device.
 */
extern bool isPlayerButtonDown(int player, unsigned int buttons);

/**
 * isButtonPressed of any player: player and buttons as isPlayerButtonDown.
 *
 * Cost: about 100 cycles. No chip.
 *
 * ### Example
 * @code{.c}
 * int players = 1;
 * if (isPlayerButtonPressed(2, BUTTON_START)) { players = 2; }
 * @endcode
 *
 * @param player 1 to GAME_PLAYERS_MAX, counting the devices with buttons, port 1's first.
 * @param buttons A BUTTON_* or several, any of them will do.
 * @return true when one of the buttons went down this frame for that player.
 */
extern bool isPlayerButtonPressed(int player, unsigned int buttons);

/**
 * Whether a player has a device with buttons: player as isPlayerButtonDown.
 *
 * Cost: about 100 cycles. No chip.
 *
 * ### Example
 * @code{.c}
 * const int players = isPlayerConnected(2) ? 2 : 1;
 * @endcode
 *
 * @param player 1 to GAME_PLAYERS_MAX, counting the devices with buttons, port 1's first.
 * @return true when the player has a device with buttons.
 */
extern bool isPlayerConnected(int player);

/*
 * Sounds.
 *
 * Janus's 68000 sound driver plays them, so a program with sound embeds it, with the 68000's toolchain:
 * saturn_add_sound_driver(\<program\>) (without it, the link stops at janus_sound_driver_m68k).
 */

/// A sound satasset converted (saturn_add_asset's FORMAT pcm): SOUND_ASSET(engine, ENGINE).
typedef struct SoundAsset {
	/** Pointer to the sound's sample data. */
	const void *data;
	/** The number of samples in the sound. */
	uint32_t samples;
	/** The sound's FNS, from the converted asset. */
	uint16_t fns;
	/** The sound's octave. */
	uint8_t octave;
	/** The sound's bits, from the converted asset. */
	uint8_t bits;
} SoundAsset;

/** Builds a SoundAsset from a satasset converted with FORMAT pcm. */
#define SOUND_ASSET(symbol, SYMBOL)                                                                        \
	{ .data = (symbol), .samples = SYMBOL##_SAMPLES, .fns = SYMBOL##_FNS, .octave = SYMBOL##_OCT,      \
	  .bits = SYMBOL##_BITS }

/// A loaded sound. The fields are the layer's.
typedef struct Sound {
	/** The address of the sound in sound RAM. */
	uint32_t address;
	/** The length of the sound. */
	uint32_t length;
	/** The sound's ring value. */
	uint32_t ring;
	/** The sound's FNS. */
	short fns;
	/** The sound's octave. */
	signed char octave;
	/** The sound's bits8 flag. */
	bool bits8;
} Sound;

/**
 * Loads a sound into the sound RAM.
 *
 * asset: the sound; its data isn't read after this call. Returns the sound. The first one also loads and starts the
 * 68000's driver, and from then on the SCSP is the driver's. An assert stops one that doesn't fit: the sound RAM is
 * 512 KB, less the driver, and unloadSounds frees it whole.
 *
 * Cost: a write of 16 bits to the sound RAM for each 2 bytes, at load.
 *
 * ### Example
 * @code{.c}
 * #include "jump.h"
 * static const SoundAsset jump_asset = SOUND_ASSET(jump, JUMP);
 * static Sound jump_sound;
 * void startSounds(void) { jump_sound = loadSound(&jump_asset); }
 * @endcode
 *
 * @param asset The sound to load; its data isn't read after this call.
 * @return The loaded sound, ready to play.
 */
extern Sound loadSound(const SoundAsset *asset);

/**
 * Plays a sound once, at full volume, in the centre.
 *
 * sound: from loadSound, at the rate it was recorded at. Played again before its end, it starts over. Each sound
 * takes one of the SCSP's slots while it plays, GAME_SOUND_SLOTS of them less the music's; its priority is
 * GAME_SOUND_PRIORITY, and with no slot free it is played as playSoundPriority says. Its end is worked out from its
 * length, so its slot is free up to 5 frames after it. The
 * 68000's driver keys it on.
 *
 * Cost: about 1,200 cycles, with 18 accesses to the sound RAM; more when the driver has 15 commands waiting, as it
 * waits for them.
 *
 * ### Example
 * @code{.c}
 * extern Sound engine; // the program's own, loaded before
 * playSound(engine);
 * @endcode
 *
 * @param sound The sound from loadSound, played once at full volume in the centre.
 */
extern void playSound(Sound sound);

/**
 * Plays a sound with a volume and a place, once or over and over.
 *
 * volume: 0 to GAME_VOLUME_MAX, the loudest; a step down is about 0.4 dB (the slot's TL, ST-077-R2, p. 72). pan:
 * -GAME_PAN_MAX (the left) to GAME_PAN_MAX (the right), 0 the centre; a step takes 3 dB off the other side (DIPAN,
 * p. 86). loop: from its end it goes back to its first sample, until stopSound; its last sample must be its first
 * again (p. 38). The rest as playSound. A looped one gives way only to a sound of a greater priority than its own.
 *
 * Cost: playSound's.
 *
 * ### Example
 * @code{.c}
 * extern Sound engine; // the program's own, loaded before
 * playSoundEx(engine, 180, -5, true);
 * @endcode
 *
 * @param sound The sound from loadSound.
 * @param volume 0 to GAME_VOLUME_MAX, the loudest.
 * @param pan -GAME_PAN_MAX (left) to GAME_PAN_MAX (right), 0 the centre.
 * @param loop true to repeat from the first sample until stopSound.
 */
extern void playSoundEx(Sound sound, int volume, int pan, bool loop);
/**
 * Plays a sound with a priority: what gives way when more sounds are asked for than there are slots (#1243).
 *
 * With a slot free, or the sound already playing, as playSoundEx: the priority is kept with it. With every slot
 * taken, one of them gives way: of those of a priority no greater than this one (a looped one, of a lesser priority),
 * the one of least priority; among equals the quietest (the volume it was played with), and then the oldest. When
 * none of them may, this sound isn't played and the call returns false.
 *
 * The one that gives way is keyed off at once, and the new one starts at the end of this frame or of the next, in
 * endFrame, when the slot has released (about 6 ms): keyed on over what plays, it would click. It counts as playing
 * from this call on. A sound that gave way is over for good: isSoundPlaying says false and stopSound does nothing to
 * what took its slot. playSound and playSoundEx play at GAME_SOUND_PRIORITY.
 *
 * Cost: playSound's; taking a slot, also a key off's command and the wait for the driver to take it
 * (scsp_sound_sync), not measured.
 *
 * ### Example
 *
 * @code{.c}
 * extern Sound engine, crash, step; // the program's own, loaded before
 * playSoundPriority(engine, GAME_VOLUME_MAX, 0, true, 2); // a loop only a priority above 2 takes
 * playSoundPriority(crash, GAME_VOLUME_MAX, 0, false, 1);
 * playSoundPriority(step, 160, -3, false, -1); // the first to give way
 * @endcode
 *
 * @param sound The sound from loadSound.
 * @param volume 0 (silent) to GAME_VOLUME_MAX.
 * @param pan -GAME_PAN_MAX (left) to GAME_PAN_MAX (right).
 * @param loop true to repeat from the first sample until stopSound.
 * @param priority How much it matters: a greater one more. GAME_SOUND_PRIORITY is playSound's.
 * @return false when every slot plays a sound that matters more, and this one isn't played.
 */
extern bool playSoundPriority(Sound sound, int volume, int pan, bool loop, int priority);

/**
 * Stops a sound, if it plays: its slot is keyed off and free.
 *
 * sound: from loadSound.
 *
 * Cost: as playSound's when it has played, else about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Sound engine; // the program's own, loaded before
 * stopSound(engine);
 * @endcode
 *
 * @param sound The sound from loadSound to stop.
 */
extern void stopSound(Sound sound);

/**
 * Whether a sound still plays, by its length, up to 5 frames after its end; a looped one does until stopSound.
 *
 * sound: from loadSound. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Sound voice, next; // the program's own, loaded before
 * if (!isSoundPlaying(voice)) { playSound(next); }
 * @endcode
 *
 * @param sound The sound from loadSound to check.
 * @return true when the sound still plays, up to 5 frames after its end.
 */
extern bool isSoundPlaying(Sound sound);

/**
 * Stops and forgets every sound and all the music, and frees the sound RAM: for a game that loads each level's.
 *
 * The 68000's driver starts again. A sound or a song loaded before isn't valid any more.
 *
 * Cost: the driver's copy into sound RAM, as the first loadSound.
 *
 * ### Example
 * @code{.c}
 * extern const SoundAsset boss_asset; // the program's own
 * static Sound boss_sound;
 * unloadSounds(); boss_sound = loadSound(&boss_asset);
 * @endcode
 */
extern void unloadSounds(void);

/*
 * Music, with the same driver as the sounds.
 */

/// A song satasset converted from a .mid and its .sf2 (saturn_add_asset's FORMAT song SOUNDFONT <file.sf2>, after
/// saturn_add_sound_driver) or from a tracker's module (FORMAT song alone): MUSIC_ASSET(stage1, STAGE1).
typedef struct MusicAsset {
	/** Pointer to the song's image. */
	const void *data;
	/** The size of the song, from the converted asset. */
	uint32_t size;
} MusicAsset;

/** Builds a MusicAsset from an asset converted with FORMAT song. */
#define MUSIC_ASSET(symbol, SYMBOL)	{ .data = (symbol), .size = SYMBOL##_SIZE }

/// A loaded song. voices and tracks are the game's to read; the rest is the layer's.
typedef struct Music {
	/** The song's address in sound RAM, where its image and samples were loaded. */
	uint32_t address;
	/** The song's size in sound RAM; the layer's, not the game's. */
	uint32_t size;
	/** How many voices the song uses; the game reads it to know which sound slots the music took. */
	short voices;
	/**
	 * The song's tracks, the game's to read; they can be changed while it plays with scsp_sound_song_tracks_set
	 * (scsp.h).
	 */
	short tracks;
} Music;

/**
 * Loads a song.
 *
 * asset: the song; its data isn't read after this call. Returns the music. A song's image and its samples go to the
 * sound RAM, and an assert stops one that doesn't fit. From then on the last slots, one for each of its voices, are
 * the music's, and the sounds play on the rest; with several songs, as many as the one with the most voices. An
 * assert stops a song loaded while a sound plays on one of those slots: load the music before playing sounds.
 *
 * Cost: a write of 16 bits to the sound RAM for each 2 bytes, at load.
 *
 * ### Example
 * @code{.c}
 * #include "stage1.h"
 * static const MusicAsset stage1_asset = MUSIC_ASSET(stage1, STAGE1);
 * static Music stage1_music;
 * void startStage1(void) { stage1_music = loadMusic(&stage1_asset); }
 * @endcode
 *
 * @param asset The song to load; its data isn't read after this call.
 * @return The loaded music, ready to play.
 */
extern Music loadMusic(const MusicAsset *asset);

/**
 * Plays a song from its start; the one playing stops.
 *
 * music: from loadMusic. loop: at its end it starts over; without it, it stops there. The 68000's driver plays it,
 * with no work of the SH-2's. Its tempo and its tracks can be changed while it plays with scsp_sound_song_tempo_set
 * and scsp_sound_song_tracks_set (scsp.h).
 *
 * Cost: playSound's.
 *
 * ### Example
 * @code{.c}
 * extern const MusicAsset stage1_asset; // the program's own, loaded before
 * Music stage1_music = loadMusic(&stage1_asset);
 * playMusic(stage1_music, true);
 * @endcode
 *
 * @param music The song from loadMusic.
 * @param loop true to start over at the end.
 */
extern void playMusic(Music music, bool loop);

/**
 * Stops the music, if it plays: its notes end as their instruments do.
 *
 * Cost: playSound's. The SCSP, through the driver.
 *
 * ### Example
 * @code{.c}
 * stopMusic();
 * @endcode
 */
extern void stopMusic(void);

/*
 * Animations.
 */

/// A step of an animation whose frames don't last the same, as an editor's tags make them (Animation.steps).
typedef struct AnimationStep {
	/** The sheet's frame it shows, counted from the animation's first. */
	unsigned short frame;
	/** The game frames from the animation's start to this step's end: more than the step before's. */
	unsigned short end;
} AnimationStep;

/// Frames of a sprite sheet, one after another, all as long as each other; or, with steps, any of them in any order,
/// each with its length. The game fills the first four, or first, count, loop and steps; elapsed starts at 0 and is
/// the layer's. saturn_add_asset's FORMAT animation writes one with steps for each tag of an Aseprite sprite.
typedef struct Animation {
	/// The sheet's first frame, how many there are, and the game's frames each one shows.
	unsigned short first;
	/** How many frames the animation's sheet has, or how many steps. */
	unsigned short count;
	/** How many game frames each sheet frame shows before moving to the next; not read with steps. */
	unsigned short ticks;
	/// From its last frame back to the first; without it, it stays on the last.
	bool loop;
	/** The layer's counter of game frames since the animation started; starts at 0. */
	unsigned int elapsed;
	/** The steps, count of them, for frames of different lengths; NULL for ticks each. */
	const AnimationStep *steps;
} Animation;

/**
 * Moves an animation on by one of the game's frames: once a frame, for each character that moves.
 *
 * animation: an assert stops one with a count of 0, or ticks of 0 and no steps, in this call and the next four. No
 * chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * Animation walk = { .first = 0, .count = 4, .ticks = 8, .loop = true };
 * updateAnimation(&walk); // once a frame
 *
 * // The first frame held for half a second, then two short ones.
 * static const AnimationStep blink_steps[] = { { 0, 30 }, { 1, 33 }, { 2, 36 } };
 * Animation blink = { .count = 3, .loop = true, .steps = blink_steps };
 * updateAnimation(&blink);
 * @endcode
 *
 * @param animation The animation to move on by one game frame.
 */
extern void updateAnimation(Animation *animation);

/**
 * Takes an animation back to its start. animation: as updateAnimation.
 *
 * Cost: about 100 cycles. No chip.
 *
 * ### Example
 * @code{.c}
 * Animation attack = { .first = 0, .count = 4, .ticks = 8, .loop = true };
 * if (isButtonPressed(BUTTON_B)) { resetAnimation(&attack); }
 * @endcode
 *
 * @param animation The animation to take back to its start.
 */
extern void resetAnimation(Animation *animation);

/**
 * The frame of its sheet an animation shows now. animation: as updateAnimation.
 *
 * Returns the frame, for drawSpriteFrame. No chip.
 *
 * Cost: about 100 cycles, a division among them; with steps, a search among them instead: for 64, six looks.
 *
 * ### Example
 * @code{.c}
 * extern Sprite hero; // the program's own, loaded before
 * extern Animation walk; // the program's own, as updateAnimation's example
 * int x = 160, y = 112;
 * drawSpriteFrame(hero, getAnimationFrame(&walk), x, y, FLIP_HORIZONTAL);
 * @endcode
 *
 * @param animation The animation to read.
 * @return The frame of its sheet the animation shows now, for drawSpriteFrame.
 */
extern int getAnimationFrame(const Animation *animation);

/**
 * Whether an animation that doesn't loop has shown its last frame for all its ticks. animation: as updateAnimation.
 *
 * Returns false for one that loops. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern Animation explosion; // the program's own, as updateAnimation's example
 * bool alive = true;
 * if (isAnimationOver(&explosion)) { alive = false; }
 * @endcode
 *
 * @param animation The animation to check.
 * @return true when an animation that doesn't loop has shown its last frame for all its ticks.
 */
extern bool isAnimationOver(const Animation *animation);

/**
 * A sprite's frame an animation shows now: drawSpriteFrame with getAnimationFrame.
 *
 * sprite, (x, y) and flip: as drawSpriteFrame. animation: as updateAnimation. VDP1.
 *
 * Cost: drawSprite's, and getAnimationFrame's.
 *
 * ### Example
 * @code{.c}
 * extern Sprite hero; // the program's own, loaded before
 * extern Animation walk; // the program's own, as updateAnimation's example
 * int x = 160, y = 112;
 * bool left = false;
 * drawAnimation(hero, &walk, x, y, left ? FLIP_HORIZONTAL : FLIP_NONE);
 * @endcode
 *
 * @param sprite The sprite to draw.
 * @param animation The animation whose current frame to draw.
 * @param x The horizontal position in screen dots.
 * @param y The vertical position in screen dots.
 * @param flip The flip to apply to the sprite.
 */
extern void drawAnimation(Sprite sprite, const Animation *animation, int x, int y, Flip flip);

/*
 * Tile maps.
 */

/// A tile set and its map satasset converted (saturn_add_asset's FORMAT tile4 or tile8, with CELL 16 for 16x16
/// tiles): TILE_MAP_ASSET(level, LEVEL).
///
/// The names satasset writes for a tile map, with its symbol (level) and the symbol in capitals (LEVEL), so a game's
/// own names keep clear of them (#855): the arrays \<symbol\> (the tiles), \<symbol\>_map (the map's pattern names,
/// const uint32_t) and \<symbol\>_palette (the colours), in \<symbol\>.c; the macros \<SYMBOL\>_WIDTH,
/// \<SYMBOL\>_HEIGHT, \<SYMBOL\>_BPP, \<SYMBOL\>_COLORS, \<SYMBOL\>_TILE_SIDE, \<SYMBOL\>_TILE_SIZE, \<SYMBOL\>_TILES,
/// \<SYMBOL\>_PALETTES, \<SYMBOL\>_MAP_WIDTH and \<SYMBOL\>_MAP_HEIGHT, and the include guard SATASSET_\<SYMBOL\>_H,
/// in \<symbol\>.h. A TileMap named level or level_map beside level.h is "conflicting types": the examples here
/// name it level_layer.
typedef struct TileMapAsset {
	/** The tile set's pixel data, from satasset's FORMAT tile4 or tile8. */
	const void *tiles;
	/** The tile map's indices, from satasset's map data. */
	const uint32_t *map;
	/** The colour palettes, from satasset's palette data. */
	const uint16_t *palettes;
	/** How many tiles the set has. */
	uint16_t tileCount;
	/** The tile set's tile size, from satasset's SYMBOL_TILE_SIZE. */
	uint16_t tileSize;
	/** How many tiles wide the map is. */
	uint16_t mapWidth;
	/** How many tiles tall the map is. */
	uint16_t mapHeight;
	/**
	 * One tile's side in dots: 8, or 16 for CELL 16 tiles, as rotation_map.c's assert says (PLANE_CELL_DOTS or
	 * PLANE_TILE_DOTS_BIG); the map's width in dots is mapWidth times it.
	 */
	uint8_t tileSide;
	/** How many palettes the map uses. */
	uint8_t paletteCount;
	/** Bits per pixel of the tile set (4 or 8). */
	uint8_t bpp;
} TileMapAsset;

/** Initializes a TileMapAsset from satasset's generated symbols for a tile map. */
#define TILE_MAP_ASSET(symbol, SYMBOL)                                                                     \
	{ .tiles = (symbol), .map = symbol##_map, .palettes = symbol##_palette,                            \
	  .tileCount = SYMBOL##_TILES, .tileSize = SYMBOL##_TILE_SIZE,                                     \
	  .mapWidth = SYMBOL##_MAP_WIDTH, .mapHeight = SYMBOL##_MAP_HEIGHT,                                \
	  .tileSide = SYMBOL##_TILE_SIDE, .paletteCount = SYMBOL##_PALETTES, .bpp = SYMBOL##_BPP }

/**
 * Initializes a TileMapAsset from a map drawn as a picture of its own over another's tiles (#1077): one of MAPS in
 * saturn_add_asset(mygame ground.png FORMAT tile4 MAPS trees trees.png).
 *
 * Both assets name one tile set, so loadTileMap writes the tiles once. Each map still takes all of the set's palettes in
 * colour RAM, in whole blocks of 256 colours, so pictures with few colours in common may fit only as sets of their own.
 *
 * ### Example
 * @code{.c}
 * #include "ground.h"
 * static const TileMapAsset ground_asset = TILE_MAP_ASSET(ground, GROUND);
 * static const TileMapAsset trees_asset = TILE_MAP_ASSET_NAMED(ground, GROUND, trees, TREES);
 * static TileMap ground_layer, trees_layer;
 * void startLevel(void)
 * {
 *     ground_layer = loadTileMap(&ground_asset);
 *     trees_layer = loadTileMap(&trees_asset); // over the ground, with the same tiles
 * }
 * @endcode
 */
#define TILE_MAP_ASSET_NAMED(symbol, SYMBOL, name, NAME)                                                   \
	{ .tiles = (symbol), .map = symbol##_##name##_map, .palettes = symbol##_palette,                   \
	  .tileCount = SYMBOL##_TILES, .tileSize = SYMBOL##_TILE_SIZE,                                     \
	  .mapWidth = SYMBOL##_##NAME##_MAP_WIDTH, .mapHeight = SYMBOL##_##NAME##_MAP_HEIGHT,              \
	  .tileSide = SYMBOL##_TILE_SIDE, .paletteCount = SYMBOL##_PALETTES, .bpp = SYMBOL##_BPP }

/// A loaded tile map. width and height are its dots, the game's to read (a camera's limits); index and unloads are the
/// layer's: the unloadTileMaps calls before it was loaded, so one from before the last stops on an assert.
typedef struct TileMap {
	/** The layer's scroll plane index (NBG0 to NBG3). */
	int index;
	/** The map's width in screen dots, for the game's camera limits. */
	int width;
	/** The map's height in screen dots, for the game's camera limits. */
	int height;
	/**
	 * The layer's count of unloadTileMaps calls before this map was loaded, so one from before the last stops on an
	 * assert.
	 */
	uint32_t unloads;
} TileMap;

/// What getTile returns outside the map.
#define GAME_NO_TILE			(-1)

/**
 * Loads a tile map: up to GAME_TILE_MAPS_MAX, each over the ones loaded before it and all of them under the sprites.
 *
 * asset: the map; its tiles, palettes and map stay where they are while it is loaded. Returns the map, which shows
 * once drawTileMap draws it. The maps take the VDP2's scroll planes NBG0 to NBG3 in order (liblayer2d's
 * scroll_plane.h, which works out the banks and the cycle patterns): their tiles go to VDP2 VRAM, all but the top
 * 16 KB of bank B1, their pattern names to B1, and their palettes to colour RAM's entries 0 to 1023. The map is also
 * copied to work RAM, 4 bytes a tile. A map's tiles may take more than a bank, 128 KB: the banks after it too. An
 * assert stops what doesn't fit: liblayer2d's "plane_banks: ..." for the tiles and the names, and "plane: ..." for the
 * colours.
 *
 * Maps whose assets name the same tiles array have the tiles in VRAM once (#1074), each with its own map and palettes:
 * the array's address is what tells, so two arrays with the same bytes are two sets. The one with the most
 * tiles is loaded first: a map with more tiles than the ones before it has a set of its own. Maps drawn as pictures of
 * their own share one through TILE_MAP_ASSET_NAMED (#1077), and so do the parts of one picture: the second example's
 * has two maps of 32 x 32 tiles, one above the other.
 *
 * It can be called anywhere in a frame, a scene's enter too: the maps the frame drew before it stay on, where they
 * were drawn, as the frame's calls say (#374). The screen goes off with the load and comes back with the frame's
 * endFrame, so the loads of a scene's enter make one dark span, not one each (#920); a program that loads and then
 * takes long to reach endFrame stays dark meanwhile.
 *
 * Cost: at load, and not before: two fields and as long as it takes to write every loaded map again, and the maps the
 * frame drew before it once more, at their places. The screen is off until endFrame.
 *
 * ### Example
 * @code{.c}
 * #include "level.h"
 * static const TileMapAsset level_asset = TILE_MAP_ASSET(level, LEVEL);
 * static TileMap level_layer;
 * void startLevel(void) { level_layer = loadTileMap(&level_asset); }
 * @endcode
 *
 * ### Example
 * @code{.c}
 * #include "world.h" // a picture of 32 x 64 tiles: the hills, and the trees below them
 * static TileMapAsset hills_asset = TILE_MAP_ASSET(world, WORLD);
 * static TileMapAsset trees_asset = TILE_MAP_ASSET(world, WORLD);
 * static TileMap hills, trees;
 * void startWorld(void)
 * {
 *     hills_asset.mapHeight = trees_asset.mapHeight = 32;
 *     trees_asset.map = &world_map[32 * WORLD_MAP_WIDTH];
 *     hills = loadTileMap(&hills_asset);
 *     trees = loadTileMap(&trees_asset); // over the hills, with the hills' tiles
 * }
 * @endcode
 *
 * @param asset The tile map to load; its tiles, palettes and map stay where they are while it is loaded.
 * @return The loaded tile map, which shows once drawTileMap draws it.
 */
extern TileMap loadTileMap(const TileMapAsset *asset);

/**
 * Takes every tile map off the screen and frees what they took: for a game that loads each level's.
 *
 * A map loaded before isn't valid any more, nor shown, though this frame drew it before: drawTileMap, setTileMapFront
 * and getTile stop it with an assert, "game2d: a tile map from before unloadTileMaps", even once a new map takes its
 * plane (#385). The VDP2's registers. With maps loaded, the screen goes off until the frame's endFrame, as with a load
 * (#920).
 *
 * Cost: up to a field.
 *
 * ### Example
 * @code{.c}
 * extern const TileMapAsset level2_asset; // the program's own
 * static TileMap level_layer;
 * unloadTileMaps(); level_layer = loadTileMap(&level2_asset);
 * @endcode
 */
extern void unloadTileMaps(void);

/**
 * Puts a tile map over the sprites, the shapes and the text, or back under them.
 *
 * map: from loadTileMap. front: over them. Up to two maps go over them, and an assert stops a third. The VDP2's
 * priorities, from this frame on; text.h's and draw_list.h's drawings go under it too, as they are sprites.
 *
 * Cost: about 200 cycles. No command and no dots.
 *
 * ### Example
 * @code{.c}
 * extern TileMap trees; // the program's own, loaded before
 * setTileMapFront(trees, true);
 * @endcode
 *
 * @param map The tile map from loadTileMap to put over or under the sprites.
 * @param front true to put it over the sprites, shapes and text.
 */
extern void setTileMapFront(TileMap map, bool front);

/// setTileMapLineScroll's offsets: one a display line.
#define GAME_LINE_SCROLL_LINES		GAME_HEIGHT

/**
 * Moves each display line of a tile map across by its own offset: waves, heat, a road's curve, parallax by bands
 * (#717).
 *
 * map: the first or the second map loaded (NBG0 and NBG1 have the VDP2's line scroll tables, ST-058-R2 5.3, p. 131);
 * an assert stops another. offsets: GAME_LINE_SCROLL_LINES ints, offsets[i] the dots line i of the screen shows the
 * map further right than drawTileMap put it, -1024 to 1023; NULL takes the line scroll off. The table is copied:
 * the array may change after the call. The map must fill its page whole, a side of 64, 32, 16, 8, 4, 2 or 1 tiles
 * (liblayer2d's scroll_plane: the lines show rows and columns outside the scroll's window), or the load's assert
 * names it.
 *
 * The frame's table goes in with its VDP2 registers, in the vertical blank where they are committed (both
 * syncs, setFrameSync), so the lines change with the sprites and never in the middle of a field. The first call
 * for a map places the maps again (the table's VRAM is planned with theirs), with the display off until endFrame, as
 * a load does (#920): call it first where a load would go, then every frame as needed.
 *
 * Cost: GAME_LINE_SCROLL_LINES words copied, about 2,000 cycles, and as many written into VRAM in the blank.
 * //? The cycles are an estimate (a word a few cycles); cost.py hasn't measured it.
 *
 * ### Example
 * @code{.c}
 * extern TileMap sea; // the program's own, loaded before
 * extern const int sine_table[64]; // the program's own, a turn in 64 steps
 * int waves[GAME_LINE_SCROLL_LINES];
 * static int t = 0;
 * for (int i = 0; i < GAME_LINE_SCROLL_LINES; i++) waves[i] = sine_table[(i + t) & 63] >> 4;
 * setTileMapLineScroll(sea, waves);
 * @endcode
 *
 * @param map The first or the second map loaded (NBG0 or NBG1); an assert stops another.
 * @param offsets GAME_LINE_SCROLL_LINES ints, offsets[i] the dots line i shows the map further right, -1024 to 1023;
 * 	        NULL takes the line scroll off.
 */
extern void setTileMapLineScroll(TileMap map, const int *offsets);

/**
 * Draws a tile map in blocks of size x size dots, each the colour of its top-left dot (ST-058-R2 p. 117): a
 * transition, a hit, a dream (#717).
 *
 * map: any map loaded. size: 1 (none) to 16. The VDP2 has one mosaic size for all its screens (MZCTL, p. 118):
 * maps with a mosaic share it, so a new size over 1 is at once that of every map that has a mosaic (#859), and 1
 * takes the mosaic off this map alone. Its VDP2 register goes with the frame's, from this frame on. The blocks lie on
 * the screen's grid, from its top-left dot.
 *
 * Cost: about 200 cycles. No command and no dots.
 *
 * ### Example
 * @code{.c}
 * extern TileMap level_layer; // the program's own, a loaded map
 * int fade_step = 0;
 * setTileMapMosaic(level_layer, 1 + fade_step / 4);
 * @endcode
 *
 * @param map Any map loaded.
 * @param size The block size in dots, 1 (none) to 16; over 1, the size of every map that has a mosaic.
 */
extern void setTileMapMosaic(TileMap map, int size);

/// setTileMapBlend's share: the map's colour whole, no colour calculation.
#define GAME_BLEND_NONE			32

/**
 * Blends a tile map with what is under it: fog, water, glass, a ghost level (#718).
 *
 * map: any map loaded. share: the map's part of each dot's colour in 32nds, 0 to 31, the rest the colour of what is
 * under it (the next map, the sprites under it, or the back screen); GAME_BLEND_NONE (32) turns it off, the map's
 * colour whole. The VDP2's colour calculation by the top image's ratio (ST-058-R2 12, pp. 240-244): top : second =
 * (31 - n) : (n + 1) with n = 31 - share. It works where the map is the top image: a sprite or a map over it hides
 * it as usual. Its registers go with the frame's, from this frame on.
 * //? How the VDP2 rounds the blend isn't in the manual's table: a channel may be a level either way (cc_ratio.py).
 *
 * Cost: about 300 cycles. No command and no dots.
 *
 * ### Example
 * @code{.c}
 * extern TileMap fog; // the program's own, loaded before
 * setTileMapBlend(fog, 12);
 * @endcode
 *
 * @param map Any map loaded.
 * @param share The map's part of each dot's colour in 32nds, 0 to 31; GAME_BLEND_NONE (32) turns it off.
 */
extern void setTileMapBlend(TileMap map, int share);

/// The VDP2's two windows (ST-058-R2 chapter 8): each a rectangle (setWindow) or a span a line (setWindowLines).
#define GAME_WINDOWS			2
/** The VDP2's two windows (ST-058-R2 chapter 8): each a rectangle (setWindow) or a span a line (setWindowLines). */
typedef enum ScreenWindow {
	/** The VDP2's first window. */
	SCREEN_WINDOW_0,
	/** The VDP2's second window. */
	SCREEN_WINDOW_1
} ScreenWindow;

/// Where a tile map shows with a window (setTileMapWindow).
typedef enum WindowShow {
	/** Shows a tile map whole, ignoring any window. */
	WINDOW_SHOWS_ALL,
	/** Shows a tile map only inside the window. */
	WINDOW_SHOWS_INSIDE,
	/** Shows a tile map only outside the window. */
	WINDOW_SHOWS_OUTSIDE
} WindowShow;

/// One line of a line window: its first dot and its width.
typedef struct WindowSpan {
	/** The first dot of the span on the screen. */
	int x;
	/** The width of the span in dots. */
	int width;
} WindowSpan;

/**
 * Makes a window a rectangle on the screen (#718).
 *
 * window: SCREEN_WINDOW_0 or SCREEN_WINDOW_1. (x, y), width, height: the screen's dots, the camera not taken, a dot
 * or more each way and all of it on the screen; an assert stops another. It takes the place of the window's lines.
 * The window does nothing until a map uses it (setTileMapWindow). Its registers go with the frame's.
 *
 * Cost: about 200 cycles. No command and no dots.
 *
 * ### Example
 * @code{.c}
 * setWindow(SCREEN_WINDOW_0, 200, 20, 80, 80);
 * @endcode
 *
 * @param window SCREEN_WINDOW_0 or SCREEN_WINDOW_1.
 * @param x The rectangle's left dot on the screen.
 * @param y The rectangle's top dot on the screen.
 * @param width The rectangle's width in dots, one or more.
 * @param height The rectangle's height in dots, one or more.
 */
extern void setWindow(ScreenWindow window, int x, int y, int width, int height);

/**
 * Makes a window one span a line: a beam, a spotlight, a wipe, a shape (#718).
 *
 * window: SCREEN_WINDOW_0 or SCREEN_WINDOW_1. y, count: the screen's lines y to y + count - 1, all on it. spans:
 * count of them, spans[i] line y + i's, a dot or more on the screen; the lines outside are outside the window. The
 * table is copied: the array may change after the call. It goes into VRAM libgame2d keeps (the first call places the
 * tile maps around it, as setTileMapLineScroll's does), in the vertical blank where the frame's registers are
 * committed, so the window changes with the sprites.
 * //? A line with no dot in the window (a start past its end) isn't in our copy of the manual: every line has one.
 *
 * Cost: count * 2 words worked out, about 10 cycles a line, and written into VRAM in the blank.
 *
 * ### Example
 * @code{.c}
 * extern const WindowSpan beam_spans[80]; // the program's own, a span a line
 * setWindowLines(SCREEN_WINDOW_1, 120, 80, beam_spans);
 * @endcode
 *
 * @param window SCREEN_WINDOW_0 or SCREEN_WINDOW_1.
 * @param y The first screen line the window covers.
 * @param count The number of lines and spans, one or more.
 * @param spans count spans, spans[i] line y + i's; the table is copied.
 */
extern void setWindowLines(ScreenWindow window, int y, int count, const WindowSpan *spans);

/**
 * Shows a tile map only inside a window, only outside it, or whole again (#718).
 *
 * map: any map loaded. window: the window. show: WINDOW_SHOWS_INSIDE, WINDOW_SHOWS_OUTSIDE or WINDOW_SHOWS_ALL. Where
 * the map isn't shown, what is under it shows (the VDP2's transparent process window, ST-058-R2 8, p. 193). One window
 * a map. Its registers go with the frame's.
 *
 * Cost: about 200 cycles. No command and no dots.
 *
 * ### Example
 * @code{.c}
 * extern TileMap lit_room; // the program's own, loaded before
 * setTileMapWindow(lit_room, SCREEN_WINDOW_1, WINDOW_SHOWS_INSIDE);
 * @endcode
 *
 * @param map Any map loaded.
 * @param window The window to use.
 * @param show WINDOW_SHOWS_INSIDE, WINDOW_SHOWS_OUTSIDE or WINDOW_SHOWS_ALL.
 */
extern void setTileMapWindow(TileMap map, ScreenWindow window, WindowShow show);

/// drawRotationFloor's eye: its distance from the screen in screen dots, half the screen's width, so the screen
/// spans 90 degrees across.
#define GAME_FLOOR_FOCAL		(GAME_WIDTH / 2)

/// The loaded rotation map: width and height its dots, unloads the layer's (as TileMap's).
typedef struct RotationMap {
	/** The map's width in dots. */
	int width;
	/** The map's height in dots. */
	int height;
	/**
	 * The count of unloadRotationMap calls when the map was loaded; an assert compares it, so a map from before the
	 * last unload is no longer loaded.
	 */
	uint32_t unloads;
} RotationMap;

/**
 * Loads a map onto the rotation screen, RBG0, to turn and scale whole or to lay as a floor (#720).
 *
 * asset: a tile map's (satasset tile4 or tile8, TILE_MAP_ASSET), its sides one, two or four pages (64, 128 or 256
 * tiles of 8x8, 32, 64 or 128 of 16x16; rotation_plane.h). One at a time; an assert stops a second. It takes
 * VRAM-A0 and A1 whole (a bank the rotation screen reads is its own, RAMCTL RDBS, p. 149), so the tile maps are
 * placed again in VRAM-B0 and B1, and the last 256 colours of theirs; its tables go at VRAM-B1's end, under
 * libgame2d's. It is behind every tile map, and the sprites over it. It shows in the frames that draw it.
 *
 * Cost: its tiles and map written into VRAM and two fields, the display off until endFrame, as loadTileMap's.
 *
 * ### Example
 * @code{.c}
 * extern const TileMapAsset emblem_asset; // the program's own
 * RotationMap emblem = loadRotationMap(&emblem_asset);
 * @endcode
 *
 * @param asset A tile map's asset (tile4 or tile8), its sides one, two or four pages; one at a time.
 * @return The loaded rotation map, its width and height in dots.
 */
extern RotationMap loadRotationMap(const TileMapAsset *asset);

/// What the rotation map shows past its sides (setRotationMapOutside, #857).
typedef enum MapOutside {
	/// The map again, every way, as a tile map does.
	MAP_OUTSIDE_REPEAT,
	/// Nothing: what is behind the map shows.
	MAP_OUTSIDE_TRANSPARENT
} MapOutside;

/**
 * Chooses what the rotation map shows past its sides: the map again (as it is loaded) or nothing (#857).
 *
 * It holds until the next call or unloadRotationMap, and it is the frame's: drawRotationMap and drawRotationFloor of
 * the frame show it, whether they come before or after this call. It is the VDP2's screen-over process (PLSZ RxOVR,
 * p. 81). Transparent needs a map of 512 x 512 or 2048 x 2048 dots, the two areas the VDP2 can cut at (4.10, p. 115;
 * an assert stops the others). A smaller picture goes into the middle of such a map, with colour 0 around it.
 *
 * With MAP_OUTSIDE_TRANSPARENT the point drawRotationMap and drawRotationFloor take is held within 7,936 dots of the
 * map's origin, the most the parameter table holds: a map farther than that is off the screen at a scale of 9 or more,
 * as it would be at the point itself; below that scale, or on a floor's far lines, it shows where that limit puts it.
 *
 * Cost: a register, written with the frame's.
 *
 * ### Example
 * @code{.c}
 * extern RotationMap emblem; // the program's own, loaded before
 * setRotationMapOutside(emblem, MAP_OUTSIDE_TRANSPARENT);
 * drawRotationMap(emblem, 256, 256, getFrameCount() * 256, GAME_SCALE_ONE);
 * @endcode
 *
 * @param map The loaded rotation map.
 * @param outside MAP_OUTSIDE_REPEAT or MAP_OUTSIDE_TRANSPARENT.
 */
extern void setRotationMapOutside(RotationMap map, MapOutside outside);

/**
 * Takes the rotation map off the screen and frees it; the tile maps may take VRAM-A again at their next load (#720).
 *
 * Cost: a field, the screen off before its map goes and until the frame's endFrame (#920).
 *
 * ### Example
 * @code{.c}
 * unloadRotationMap();
 * @endcode
 */
extern void unloadRotationMap(void);

/**
 * Shows the rotation map turned and scaled, this frame (#720).
 *
 * (x, y): the map's dot shown at the screen's centre, the camera taken, any int: past the map's sides it is taken
 * inside them, as the map repeats across the plane (#862), unless setRotationMapOutside made it transparent past them.
 * angle: clockwise on the screen, GAME_TURN a turn, as drawSpriteRotated's, in the sine table's 1024 steps a turn.
 * scale: GAME_SCALE_ONE its size, 512 twice it, 3 or more (the VDP2 takes under 128 map dots a screen dot, Figure 6.2,
 * p. 154).
 * The screen dot (H, V) shows map point R(-angle) (H - 160, V - 112) * 256 / scale + (x, y), rotation_plane.h's
 * formula, its matrix in steps of 2^-10. Written into VRAM in the blank where the frame's registers are committed.
 *
 * Cost: the parameter table worked out and written in the blank, about 2,000 cycles. //? An estimate.
 *
 * ### Example
 * @code{.c}
 * extern RotationMap emblem; // the program's own, loaded before
 * drawRotationMap(emblem, 256, 256, getFrameCount() * 256, GAME_SCALE_ONE);
 * @endcode
 *
 * @param map The loaded rotation map.
 * @param x The map's dot shown at the screen's centre horizontally, the camera taken.
 * @param y The map's dot shown at the screen's centre vertically, the camera taken.
 * @param angle Clockwise on the screen in the sine table's 1024 steps a turn.
 * @param scale GAME_SCALE_ONE its size, 512 twice it, 3 or more.
 */
extern void drawRotationMap(RotationMap map, int x, int y, int angle, int scale);

/**
 * Lays the rotation map as a floor in perspective under a horizon, this frame (#720).
 *
 * (x, y): the map point under the eye, any int, as drawRotationMap's. heading: the way the eye looks along the map,
 * GAME_TURN a turn. height: the eye's height over the map, 1 to 127 map dots. horizon: the horizon's screen line,
 * 0 to GAME_HEIGHT - 2: the lines
 * on and above it are transparent (a sky map or the back screen shows there). The eye is GAME_FLOOR_FOCAL dots
 * from the screen on its middle column; line V under the horizon shows the map at depth height * GAME_FLOOR_FOCAL /
 * (V - horizon) (rotation_floor_t). Written into VRAM in the blank where the frame's registers are committed; a
 * frame that turns from drawRotationMap to a floor or back shows its first table with the frame before's
 * coefficient setting (KTCTL).
 *
 * Cost: in the blank, a coefficient a line worked out and written when the height or the horizon aren't the frame
 * before's, about 6,500 cycles, and about 600 when they are (measured apart from cost.py, #929; the native doesn't
 * charge the division unit's wait, chevoz#217).
 *
 * ### Example
 * @code{.c}
 * extern RotationMap track; // the program's own, loaded before
 * int car_x = 256, car_y = 256, car_heading = 0;
 * drawRotationFloor(track, car_x, car_y, car_heading, 24, 80);
 * @endcode
 *
 * @param map The loaded rotation map.
 * @param x The map point under the eye horizontally.
 * @param y The map point under the eye vertically.
 * @param heading The way the eye looks along the map, GAME_TURN a turn.
 * @param height The eye's height over the map, 1 to 127 map dots.
 * @param horizon The horizon's screen line, 0 to GAME_HEIGHT - 2.
 */
extern void drawRotationFloor(RotationMap map, int x, int y, int heading, int height, int horizon);

/**
 * A tile map, in this frame: one that a frame doesn't draw isn't on the screen.
 *
 * map: from loadTileMap, once a frame (an assert stops the second). (x, y): where its top-left dot goes, or where it
 * is in the world, with a camera. It repeats past its edges, every way. Its transparent dots show what is under. A
 * VDP2 scroll plane's scroll, exact to the dot, which changes with the frame. An assert stops a map more than 32,767
 * dots off.
 *
 * Cost: no command and no dots. About 700 cycles, and, when it has moved by a tile, the tiles of the rows and
 * columns that come near the screen, each one a write to VDP2 VRAM: about 11,000 cycles for a row or a column of 64
 * 8x8 tiles (a page of 16x16 ones is 32). They are written
 * off the screen while a map of 8x8 tiles moves less than 88 dots across and 136 down a frame (80 and 136 with
 * 16x16 ones): a longer jump can show its old tiles for a field.
 *
 * ### Example
 * @code{.c}
 * extern TileMap level_layer; // the program's own, loaded before
 * Camera camera = { .x = 0, .y = 0 };
 * beginCamera(camera); drawTileMap(level_layer, 0, 0); endCamera();
 * @endcode
 *
 * @param map A map from loadTileMap, drawn once a frame.
 * @param x The x of where the map's top-left dot goes, or where it is in the world with a camera.
 * @param y The y of where the map's top-left dot goes, or where it is in the world with a camera.
 */
extern void drawTileMap(TileMap map, int x, int y);

/**
 * The tile at a dot of a map: what the hero stands on.
 *
 * map: from loadTileMap. (x, y): the dot, from the map's top left, which is the world's when the map is drawn at
 * (0, 0). Returns the tile's number in its tile set (satasset numbers them as they first appear, left to right and
 * top to bottom; a tile and its flips are one), or GAME_NO_TILE outside the map. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern TileMap level_layer; // the program's own, loaded before
 * enum { TILE_FLOOR = 1 }; // the number of the map's floor tile
 * int x = 160, y = 112;
 * bool falling = true;
 * if (getTile(level_layer, x, y + 16) == TILE_FLOOR) { falling = false; }
 * @endcode
 *
 * @param map A map from loadTileMap.
 * @param x The dot's column from the map's top left.
 * @param y The dot's row from the map's top left.
 * @return The tile's number in its tile set, or GAME_NO_TILE outside the map.
 */
extern int getTile(TileMap map, int x, int y);

/*
 * Collisions, between what the calls above draw: two things collide when they have a dot in common.
 */

/** A rectangle, as drawRectangle draws it. */
typedef struct Rectangle {
	/** The rectangle's x. */
	int x;
	/** The rectangle's y. */
	int y;
	/** The rectangle's width. */
	int width;
	/** The rectangle's height. */
	int height;
} Rectangle;

/**
 * Whether two rectangles, as drawRectangle draws them, have a dot in common.
 *
 * a, b: the rectangles; one with no dots collides with nothing. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * Rectangle hero_box = {10, 20, 16, 16}, coin_box = {50, 60, 8, 8};
 * int coins = 0;
 * if (checkCollisionRectangles(hero_box, coin_box)) { coins++; }
 * @endcode
 *
 * @param a The first rectangle; one with no dots collides with nothing.
 * @param b The second rectangle, the same way.
 * @return true when the two have at least one dot in common.
 */
extern bool checkCollisionRectangles(Rectangle a, Rectangle b);

/**
 * Whether two circles collide: their centres are closer than both radiuses and 1.
 *
 * (x0, y0), radius0, (x1, y1), radius1: each circle, as drawCircle takes it. Each circle reaches radius + 1/2, as
 * drawCircle's; two that touch at a slant can collide with no dot in common. An assert stops a negative radius. No
 * chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * int x = 10, y = 20, enemy_x = 50, enemy_y = 60;
 * extern void hit(void); // the program's own
 * if (checkCollisionCircles(x, y, 8, enemy_x, enemy_y, 12)) { hit(); }
 * @endcode
 *
 * @param x0 The first circle's centre x.
 * @param y0 The first circle's centre y.
 * @param radius0 The first circle's radius, 0 or more.
 * @param x1 The second circle's centre x.
 * @param y1 The second circle's centre y.
 * @param radius1 The second circle's radius, 0 or more.
 * @return true when the centres are closer than both radiuses and 1.
 */
extern bool checkCollisionCircles(int x0, int y0, int radius0, int x1, int y1, int radius1);

/**
 * Whether a circle and a rectangle, as drawCircle and drawRectangle draw them, have a dot in common.
 *
 * (x, y), radius: the circle. rectangle: one with no dots collides with nothing. An assert stops a negative radius.
 * No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * int ball_x = 10, ball_y = 20, ball_dx = -1;
 * Rectangle paddle = { 4, 10, 4, 24 };
 * if (checkCollisionCircleRectangle(ball_x, ball_y, 4, paddle)) { ball_dx = -ball_dx; }
 * @endcode
 *
 * @param x The circle's centre x.
 * @param y The circle's centre y.
 * @param radius The circle's radius, 0 or more.
 * @param rectangle The rectangle; one with no dots collides with nothing.
 * @return true when the circle and the rectangle have a dot in common.
 */
extern bool checkCollisionCircleRectangle(int x, int y, int radius, Rectangle rectangle);

/**
 * Whether a dot is in a rectangle, as drawRectangle draws it.
 *
 * (x, y): the dot. rectangle: the rectangle. No chip.
 *
 * Cost: about 100 cycles.
 *
 * ### Example
 * @code{.c}
 * extern void press(void); // the program's own
 * int cursor_x = 160, cursor_y = 112;
 * Rectangle button = { 140, 100, 40, 24 };
 * if (checkCollisionPoint(cursor_x, cursor_y, button)) { press(); }
 * @endcode
 *
 * @param x The dot's x.
 * @param y The dot's y.
 * @param rectangle The rectangle to test against.
 * @return true when the dot is in the rectangle.
 */
extern bool checkCollisionPoint(int x, int y, Rectangle rectangle);

/*
 * Input by actions: the game asks for what it does (jump), and one place says which button does it.
 */

/// The actions, 0 to GAME_ACTIONS_MAX - 1: the game's own enum.
#define GAME_ACTIONS_MAX		32

/**
 * Says which buttons of which player do an action, in place of the ones before: for a menu that lets the player
 * choose them, too.
 *
 * action: the game's number for it. player: 1 to GAME_PLAYERS_MAX, as isPlayerButtonDown. buttons: a BUTTON_*, or
 * several, when any of them will do. An assert stops an action or a player outside its range. No chip.
 *
 * Cost: a write to work RAM.
 *
 * ### Example
 * @code{.c}
 * enum { ACTION_JUMP, ACTION_SHOOT };
 * bindAction(ACTION_JUMP, 1, BUTTON_B | BUTTON_UP);
 * @endcode
 *
 * @param action The game's number for the action, 0 to GAME_ACTIONS_MAX - 1.
 * @param player The player, 1 to GAME_PLAYERS_MAX.
 * @param buttons A BUTTON_* or several, when any of them will do.
 */
extern void bindAction(int action, int player, unsigned int buttons);

/**
 * Whether any of an action's buttons is down, as isButtonDown.
 *
 * action: one that bindAction bound; an assert stops another, in the next two calls too. No chip.
 *
 * Cost: about 200 cycles.
 *
 * ### Example
 * @code{.c}
 * enum { ACTION_SHOOT }; // bound with bindAction
 * static int charge = 0;
 * if (isActionDown(ACTION_SHOOT)) { charge++; }
 * @endcode
 *
 * @param action An action bound by bindAction.
 * @return true when any of the action's buttons is down.
 */
extern bool isActionDown(int action);

/**
 * Whether an action has just begun, as isButtonPressed: action as isActionDown.
 *
 * Cost: about 200 cycles. No chip.
 *
 * ### Example
 * @code{.c}
 * enum { ACTION_JUMP }; // bound with bindAction
 * extern Sound jump_sound; // the program's own, loaded before
 * if (isActionPressed(ACTION_JUMP)) { playSound(jump_sound); }
 * @endcode
 *
 * @param action An action bound by bindAction.
 * @return true when an action's button went down this frame.
 */
extern bool isActionPressed(int action);

/**
 * Whether an action has just ended, as isButtonReleased: action as isActionDown.
 *
 * Cost: about 200 cycles. No chip.
 *
 * ### Example
 * @code{.c}
 * enum { ACTION_SHOOT }; // bound with bindAction
 * extern void shoot(int charge); // the program's own
 * int charge = 1;
 * if (isActionReleased(ACTION_SHOOT)) { shoot(charge); }
 * @endcode
 *
 * @param action An action bound by bindAction.
 * @return true when an action's button went up this frame.
 */
extern bool isActionReleased(int action);

/*
 * Loading screens that move by themselves (#914): the last frame, animated from the V-blank-in while the game waits on
 * the drive. The pieces are liblayer2d's: a game includes <loading.h> for loading_piece_t, which says what each kind
 * touches.
 */

struct loading_piece;

/**
 * A piece of a loading screen: a tile map that moves.
 *
 * piece: filled for startLoading. map: one the last frame drew. (x, y): the dots it goes right and down a step, as
 * drawTileMap's. fields: how many fields a step lasts, from 1 (60 steps a second). The map moves inside the page of
 * 64 x 64 8x8 tiles (32 x 32 of 16x16) VDP2 VRAM holds of it: one whose sides divide that goes on for ever, and any
 * other shows a seam once it has moved more than the tiles around the screen.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * extern TileMap stars; // the program's own, loaded before
 * static loading_piece_t pieces[1];
 * loadingMapScroll(&pieces[0], stars, -1, 0, 1);
 * @endcode
 *
 * @param piece The piece to fill.
 * @param map A map from loadTileMap.
 * @param x The dots it goes to the right a step.
 * @param y The dots it goes down a step.
 * @param fields The fields a step lasts, at least 1.
 */
extern void loadingMapScroll(struct loading_piece *piece, TileMap map, int x, int y, int fields);

/**
 * A piece of a loading screen: a tile map that blinks, fields fields off and as many on.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * extern TileMap now_loading; // the program's own, loaded before
 * static loading_piece_t pieces[1];
 * loadingMapBlink(&pieces[0], now_loading, 30);
 * @endcode
 *
 * @param piece The piece to fill.
 * @param map A map from loadTileMap.
 * @param fields The fields it is hidden, and shown.
 */
extern void loadingMapBlink(struct loading_piece *piece, TileMap map, int fields);

/**
 * A piece of a loading screen: colours of a map's palette that turn, each taking the next one's place.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * extern TileMap water; // the program's own, loaded before
 * static loading_piece_t pieces[1];
 * loadingMapColors(&pieces[0], water, 0, 4, 8, 4); // colours 4 to 11 of its palette 0
 * @endcode
 *
 * @param piece The piece to fill.
 * @param map A map from loadTileMap.
 * @param palette Which of the map's palettes.
 * @param first The first colour, in the palette.
 * @param count How many, at least 2.
 * @param fields The fields a step lasts, at least 1.
 */
extern void loadingMapColors(struct loading_piece *piece, TileMap map, int palette, int first, int count, int fields);

/**
 * A piece of a loading screen: everything the frame drew with the VDP1 blinks, all at once: its text, sprites and
 * shapes, fields fields off and as many on.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * static loading_piece_t pieces[1];
 * loadingSpritesBlink(&pieces[0], 30); // a drawText("NOW LOADING") blinks
 * @endcode
 *
 * @param piece The piece to fill.
 * @param fields The fields they are hidden, and shown.
 */
extern void loadingSpritesBlink(struct loading_piece *piece, int fields);

/**
 * A piece of a loading screen: colours of a 256-colour sprite that turn, each taking the next one's place. An assert
 * stops a sprite of 16 or 32,768 colours: its dots in the frame buffer are the colours themselves.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * extern Sprite wheel; // the program's own, 256 colours, loaded before
 * static loading_piece_t pieces[1];
 * loadingSpriteColors(&pieces[0], wheel, 16, 8, 3);
 * @endcode
 *
 * @param piece The piece to fill.
 * @param sprite A 256-colour sprite from loadSprite.
 * @param first The first colour, in its palette.
 * @param count How many, at least 2.
 * @param fields The fields a step lasts, at least 1.
 */
extern void loadingSpriteColors(struct loading_piece *piece, Sprite sprite, int first, int count, int fields);

/**
 * Starts moving the last frame by itself: the game draws its loading screen, calls endFrame, then this, and loads.
 *
 * pieces: count of them, in memory until stopLoading. The VDP1's picture stays as endFrame left it, so what moves is
 * the tile maps, the colours and what blinks. Between this and stopLoading the game reads its files (fs_load, fopen's
 * reads, cd_block_sectors_read) into memory: loadTileMap and unloadTileMaps turn the display off until the next
 * endFrame, so they go after stopLoading, and so do setFrameSync and the draws of the next frame's maps.
 *
 * Cost: in each V blank, what each piece writes (loading.h).
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * #include <fs_load.h> // LIBRARIES bcl
 * extern TileMap stars; // the program's own, loaded before
 * static loading_piece_t pieces[2];
 * static uint8_t level[65536];
 * drawTileMap(stars, 0, 0);
 * drawText("NOW LOADING", 112, 180, COLOR_WHITE);
 * endFrame();
 * loadingMapScroll(&pieces[0], stars, -1, 0, 1);
 * loadingSpritesBlink(&pieces[1], 30);
 * startLoading(pieces, 2);
 * fs_load("LEVEL1.BIN", level, sizeof(level), 0);
 * stopLoading();
 * @endcode
 *
 * @param pieces The pieces, the game's until stopLoading.
 * @param count How many, at least 1.
 */
extern void startLoading(struct loading_piece *pieces, int count);

/**
 * Stops the loading screen and gives the picture back as endFrame left it. It returns after the next V-blank-in.
 *
 * ### Example
 * @code{.c}
 * #include <loading.h>
 * static loading_piece_t pieces[1];
 * loadingSpritesBlink(&pieces[0], 30);
 * startLoading(pieces, 1);
 * // ... the load ...
 * stopLoading();
 * @endcode
 */
extern void stopLoading(void);

/*
 * Scenes: the parts of a game (a title, a level, the end), one at a time.
 */

/// A scene's functions. update moves the game and draw draws it, once a frame each; enter and leave, which can be
/// left out (0), start and end the scene: what it loads, what it frees.
typedef struct Scene {
	/** Starts the scene: loads what it needs; may be 0 to leave it out. */
	void (*enter)(void);
	/** Moves the scene forward, called once a frame. */
	void (*update)(void);
	/** Draws the scene, called once a frame after update. */
	void (*draw)(void);
	/** Ends the scene: frees what it loaded; may be 0 to leave it out. */
	void (*leave)(void);
} Scene;

/**
 * Runs a game by its scenes: it is the game's loop, and never returns.
 *
 * first: the first scene, as setScene takes it. Every frame calls the scene's update, then its draw, then endFrame.
 * No chip of its own.
 *
 * Cost: two calls by pointer a frame, and endFrame.
 *
 * ### Example
 * @code{.c}
 * extern void titleUpdate(void), titleDraw(void); // the program's own
 * static const Scene title = { .update = titleUpdate, .draw = titleDraw };
 * initGame();
 * runScenes(&title);
 * @endcode
 *
 * @param first The first scene to run.
 */
extern void runScenes(const Scene *first);

/**
 * Goes to another scene when this frame ends: its leave, the next one's enter, and its first frame.
 *
 * scene: an assert stops one without its update or its draw; it stays where it is while it runs. Called again in the
 * same frame, the last one counts. The same scene starts again. No chip.
 *
 * Cost: a write to work RAM.
 *
 * ### Example
 * @code{.c}
 * extern void level1_update(void); // the program's own
 * extern void level1_draw(void); // the program's own
 * static const Scene level1 = { .update = level1_update, .draw = level1_draw };
 * if (isButtonPressed(BUTTON_START)) { setScene(&level1); }
 * @endcode
 *
 * @param scene The scene to go to when this frame ends; must have its update and its draw.
 */
extern void setScene(const Scene *scene);

__END_DECLS

#endif /* !_GAME2D_H_ */
