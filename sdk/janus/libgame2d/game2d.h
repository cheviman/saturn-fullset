/**
 *    Name:         game2d.h
 *    Description:  libgame2d, the high-level layer (#46): a game talks about the game, not the chips. One call draws
 *                  a thing, in immediate mode: each draw call adds commands to the frame's VDP1 list, and endFrame
 *                  closes the list, changes the frame buffers and reads the pads. It stands on liblayer2d and
 *                  libjanus, and a game can call those too (below).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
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
 *    GAME_COMMANDS_MAX of them. "Dots" are what the VDP1 fills. The cycles are the master SH-2's, measured on the
 *    native emulator with sdk/tests/game2d's cost disc (game2d.py --cost), rounded up to the next 100:
 *    //? the console hasn't run it.
 *
 *    What goes past a limit stops the program with an assert that names the call: more commands than the list holds
 *    (liblayer2d's "draw_list: more tables than the command table region holds"), no room in VDP1 VRAM, VDP2 VRAM,
 *    colour RAM or sound RAM, more colours of text in a frame, or more sounds at once than there are. Nothing is
 *    left out in silence. Something with no dot on the screen adds no command, as it would draw none. The asserts
 *    are libgame2d's own, so a program's Release build has them too (docs/decisions.md, #103).
 *
 *    With the middle layer (liblayer2d) and the low one (libjanus): the frame's list is liblayer2d's draw list,
 *    open between two endFrame calls, so a game adds its own commands with draw_list_sprite_add and
 *    draw_list_shape_add. This layer draws at depth GAME_DEPTH: a larger depth goes under everything it draws, a
 *    smaller one over it, and the same one in the order of the calls. A game never calls draw_list_begin,
 *    draw_list_submit or the vdp1_sync and vdp2_sync calls: endFrame does. sprite_vram_alloc, the sound driver
 *    (scsp.h) past this layer's slots and the VDP2's registers, which endFrame commits, are free to use, but for
 *    what each part of this header says it takes.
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

// The screen's dots: 320 x 224, not interlaced, on NTSC and on PAL.
#define GAME_WIDTH			320
#define GAME_HEIGHT			224

// The VDP1 commands a frame holds, with Janus's partitions (vdp1/vram.h: 2048 tables and the one it keeps): the
// list's preamble, the polygon that clears and its end aren't the game's.
#define GAME_COMMANDS_MAX		2044

// The depth of everything this layer draws in liblayer2d's draw list.
#define GAME_DEPTH			0x8000

// The largest circle drawCircle takes.
#define GAME_RADIUS_MAX			1023

// The colours drawText takes in a frame. Each one is a lookup table of VDP1 VRAM, 32 bytes.
#define GAME_TEXT_COLORS_MAX		16

// The sprites of 256 colours (sprite8) loaded at once: each takes 256 entries of colour RAM.
#define GAME_SPRITE_PALETTES_MAX	4
#define GAME_SPRITE_PALETTE_SIZE	256

// The players: an input device each, up to a 6-player multitap on both ports.
#define GAME_PLAYERS_MAX		12

// The SCSP's slots (ST-077-R2, p. 25): the sounds that play at once, less the voices of the loaded music.
#define GAME_SOUND_SLOTS		32
// A sound's loudest volume, and its furthest pan to a side.
#define GAME_VOLUME_MAX			255
#define GAME_PAN_MAX			15

// The tile maps loaded at once: the VDP2's four scroll planes, NBG0 to NBG3.
#define GAME_TILE_MAPS_MAX		4

/*
 * Colours.
 */

// A colour: the VDP1's and VDP2's RGB word, red in bits 4-0, green 9-5, blue 14-10, and bit 15, which the VDP1
// wants set on an RGB word (ST-013-R3, 6.3, p. 91).
typedef unsigned short Color;

#define COLOR_OPAQUE			0x8000

// A colour from its channels, 0 to 31 each.
#define COLOR_RGB(red, green, blue)                                                                        \
	((Color)(COLOR_OPAQUE | (((blue) & 0x1F) << 10) | (((green) & 0x1F) << 5) | ((red) & 0x1F)))

#define COLOR_BLACK			COLOR_RGB(0, 0, 0)
#define COLOR_GRAY			COLOR_RGB(16, 16, 16)
#define COLOR_WHITE			COLOR_RGB(31, 31, 31)
#define COLOR_RED			COLOR_RGB(31, 0, 0)
#define COLOR_ORANGE			COLOR_RGB(31, 16, 0)
#define COLOR_YELLOW			COLOR_RGB(31, 31, 0)
#define COLOR_GREEN			COLOR_RGB(0, 31, 0)
#define COLOR_CYAN			COLOR_RGB(0, 31, 31)
#define COLOR_BLUE			COLOR_RGB(0, 0, 31)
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
 * about 88 KB of work RAM, 10 KB of which is free again when it returns.
 *
 * Cost: up to three fields; once.
 *
 * Example: the one at this file's start.
 */
extern void initGame(void);

/**
 * Ends the frame: shows what the calls since the last one drew, reads the pads and opens the next frame.
 *
 * Closes the VDP1 list and puts it in VDP1 VRAM (SCU DMA), waits for the VDP1 to draw it and for the next vertical
 * blank, where the frame buffers change and the VDP2 takes its registers (the background, the tile maps) in the same
 * one, and reads the input layer's devices. The VDP1 draws while this call waits, not while the game runs: a frame
 * takes the fields the game's code and the VDP1's drawing need one after the other, and it is shown whole, never
 * cut. With both in a field, the game runs at 60 frames a second (50 on PAL).
 *
 * The frame buffer is cleared by the hardware during the blank for the 176 lines that fit on NTSC, and by a polygon
 * of 320 x 48 dots, the list's first command, for the rest (ST-013-R3, p. 49-50, Table 4.5).
 *
 * Cost: the wait; a command and 15,360 dots for the clear; about 18 cycles a command for the list's order.
 *
 * Example: the one at this file's start.
 */
extern void endFrame(void);

/**
 * The frames ended since initGame: 0 in the first one.
 *
 * Returns the count; it wraps after 2^32 frames (over two years). No chip.
 *
 * Cost: a read of work RAM.
 *
 * Example: if ((getFrameCount() / 30) % 2 == 0) { drawText("PRESS START", 116, 160, COLOR_WHITE); }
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
 * Example: clearBackground(COLOR_RGB(4, 8, 16));
 */
extern void clearBackground(Color color);

/*
 * The camera.
 */

// Where the camera is: the point of the world at the screen's top left.
typedef struct Camera {
	int x;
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
 * Example: beginCamera(camera); drawTileMap(level, 0, 0); drawSprite(hero, x, y); endCamera();
 */
extern void beginCamera(Camera camera);

/**
 * Back to the screen's places after beginCamera.
 *
 * Cost: a write to work RAM. No chip.
 *
 * Example: beginCamera's.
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
 * Cost: 1 command, width x height dots on the screen and about 1,000 cycles.
 *
 * Example: drawRectangle(10, 10, 100, 50, COLOR_RED);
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
 * Cost: 1 command, a dot for each step of its longer side (those past the screen too) and about 1,000 cycles.
 *
 * Example: drawLine(0, 0, GAME_WIDTH - 1, GAME_HEIGHT - 1, COLOR_WHITE);
 */
extern void drawLine(int x0, int y0, int x1, int y1, Color color);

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
 *     radius              0    1    4    8   16    30    64   112
 *     commands            1    1    5    9   19    35    75   131
 *     dots                1    9   69  225  861 2,933 13,085 39,765
 *     cycles          1,100
 *
 * A radius r takes about 1.17 x r commands; the boxes off the screen take none.
 *
 * Example: drawCircle(160, 112, 30, COLOR_BLUE);
 */
extern void drawCircle(int x, int y, int radius, Color color);

/*
 * Text.
 */

// A game's own font, as loadFont left it. The fields are the layer's.
struct text_font;
typedef struct Font {
	const struct text_font *font;
	uint32_t glyphs;
	uint32_t colors;
	uint8_t spacing;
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
 * Cost: 1 command, 64 dots and about 1,900 cycles a character, the spaces too, when the text starts on the screen;
 * text that doesn't is measured first, and none of it on the screen adds no command. The first time in a frame a
 * new colour is used, 16 writes to VDP1 VRAM.
 *
 * Example: drawText("PRESS START", 100, 200, COLOR_WHITE);
 */
extern void drawText(const char *text, int x, int y, Color color);

/**
 * The width of text drawText would draw, in dots: its longest line's.
 *
 * text: a string. Returns 8 dots a character. No chip.
 *
 * Cost: a search of the font for each character.
 *
 * Example: drawText(text, (GAME_WIDTH - measureText(text)) / 2, 100, COLOR_WHITE);
 */
extern int measureText(const char *text);

/**
 * Loads a font of the game's own.
 *
 * font: what liblayer2d's TEXT_FONT makes of satasset's font format (saturn_add_asset's FORMAT font), which stays
 * where it is while the font is used. palette: its 16 colours (<symbol>_palette). spacing: dots between two glyphs
 * of a font with widths. Returns the font. Puts its glyphs and its colours in VDP1 VRAM, and an assert stops one
 * that doesn't fit.
 *
 * Cost: a write of 32 bits to VDP1 VRAM for each 4 bytes, at load. VDP1 VRAM: its glyphs and 32 bytes.
 *
 * Example:
 *
 *     #include <text.h>
 *     #include "letters.h"
 *     static const text_font_t letters_font = TEXT_FONT(letters, LETTERS, letters_widths);
 *     const Font font = loadFont(&letters_font, letters_palette, 1);
 */
extern Font loadFont(const struct text_font *font, const uint16_t *palette, int spacing);

/**
 * Frees a font's VDP1 VRAM.
 *
 * font: from loadFont; an assert stops one that isn't loaded. It isn't used again, nor in a frame that already
 * drew with it: call it before the frame's first draw.
 *
 * Cost: none worth counting.
 *
 * Example: unloadFont(font);
 */
extern void unloadFont(Font font);

/**
 * Text in a game's own font, in the font's own colours.
 *
 * font: from loadFont. text: a UTF-8 string, as drawText's; a character the font lacks draws its '?', or nothing
 * when it has none. (x, y): the first glyph's top-left dot. A VDP1 sprite a glyph (liblayer2d's text.h).
 *
 * Cost: 1 command, the glyph's dots and about 1,900 cycles a character, as drawText.
 *
 * Example: drawTextFont(font, game_text[language][GAME_TEXT_STR_TITLE], 16, 16);
 */
extern void drawTextFont(Font font, const char *text, int x, int y);

/*
 * Sprites.
 */

// A sprite sheet satasset converted (saturn_add_asset's FORMAT sprite4, sprite8 or sprite16 with FRAME <w>x<h>).
typedef struct SpriteAsset {
	const void *data;
	const uint16_t *palette;
	uint32_t frameSize;
	uint16_t frameWidth;
	uint16_t frameHeight;
	uint16_t frames;
	uint8_t bpp;
} SpriteAsset;

// The asset of the sheet satasset wrote as <symbol>: SPRITE_ASSET(car, CAR) for 16 and 256 colours (sprite4,
// sprite8), SPRITE_ASSET_RGB(car, CAR) for 32768 (sprite16).
#define SPRITE_ASSET(symbol, SYMBOL)                                                                       \
	{ .data = (symbol), .palette = symbol##_palette, .frameSize = SYMBOL##_FRAME_SIZE,                 \
	  .frameWidth = SYMBOL##_FRAME_WIDTH, .frameHeight = SYMBOL##_FRAME_HEIGHT,                        \
	  .frames = SYMBOL##_FRAMES, .bpp = SYMBOL##_BPP }
#define SPRITE_ASSET_RGB(symbol, SYMBOL)                                                                   \
	{ .data = (symbol), .palette = 0, .frameSize = SYMBOL##_FRAME_SIZE,                                \
	  .frameWidth = SYMBOL##_FRAME_WIDTH, .frameHeight = SYMBOL##_FRAME_HEIGHT,                        \
	  .frames = SYMBOL##_FRAMES, .bpp = SYMBOL##_BPP }

// A loaded sprite. width, height and frames are the game's to read; the rest is the layer's. The width is a multiple
// of 8, as satasset pads a frame on the right with dots that show nothing.
typedef struct Sprite {
	uint32_t chars;
	uint32_t palette;
	uint32_t frameSize;
	short width;
	short height;
	short frames;
	short bpp;
} Sprite;

// How a sprite is turned over.
typedef enum Flip {
	FLIP_NONE,
	FLIP_HORIZONTAL,
	FLIP_VERTICAL,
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
 * Example:
 *
 *     #include "car.h"
 *     static const SpriteAsset car_asset = SPRITE_ASSET(car, CAR);
 *     const Sprite car_sprite = loadSprite(&car_asset);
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
 * Example: unloadSprite(boss);
 */
extern void unloadSprite(Sprite sprite);

/**
 * A sprite's first frame, at its size.
 *
 * sprite: from loadSprite. (x, y): its top-left dot. Its transparent dots show what is under. A VDP1 normal sprite,
 * exact to the dot.
 *
 * Cost: 1 command, width x height dots (the transparent ones too) and about 1,500 cycles.
 *
 * Example: drawSprite(car, 160, 120);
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
 * Example: drawSpriteFrame(hero, 2, x, y, FLIP_HORIZONTAL);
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
 * Cost: 1 command, the larger of both sizes' dots, and about 1,600 cycles.
 *
 * Example: drawSpriteScaled(boss, 0, 100, 40, boss.width * 2, boss.height * 2, FLIP_NONE);
 */
extern void drawSpriteScaled(Sprite sprite, int frame, int x, int y, int width, int height, Flip flip);

/*
 * Buttons.
 */

// The Saturn pad's buttons, and what other devices have in their place (input.h): a Mega Drive pad's, a 3D Control
// Pad's, a wheel's, a mouse's Start and a Stunner's trigger. Several together are BUTTON_A | BUTTON_C.
#define BUTTON_RIGHT			0x8000U
#define BUTTON_LEFT			0x4000U
#define BUTTON_DOWN			0x2000U
#define BUTTON_UP			0x1000U
#define BUTTON_START			0x0800U
#define BUTTON_A			0x0400U
#define BUTTON_C			0x0200U
#define BUTTON_B			0x0100U
#define BUTTON_R			0x0080U
#define BUTTON_X			0x0040U
#define BUTTON_Y			0x0020U
#define BUTTON_Z			0x0010U
#define BUTTON_L			0x0008U
#define BUTTON_MOUSE_LEFT		0x00020000U
#define BUTTON_MOUSE_RIGHT		0x00040000U
#define BUTTON_MOUSE_MIDDLE		0x00080000U
#define BUTTON_TRIGGER			0x00100000U

/**
 * Whether player 1 holds a button down.
 *
 * buttons: a BUTTON_*, or several, when any of them will do. Returns whether one is down, as endFrame last read
 * them; false with no pad. Player 1 is the first device with buttons, port 1 first. The SMPC collects the pads at
 * every vertical blank (input.h, libjanus); axes, keyboards and the pointer's place are input.h's own calls.
 *
 * Cost: about 300 cycles.
 *
 * Example: if (isButtonDown(BUTTON_A)) { x++; }
 */
extern bool isButtonDown(unsigned int buttons);

/**
 * Whether player 1 has just pressed a button: down now, and not the frame before.
 *
 * buttons: as isButtonDown; several are one button, so one pressed while another is down isn't a press. No chip.
 *
 * Cost: about 300 cycles.
 *
 * Example: if (isButtonPressed(BUTTON_START)) { paused = !paused; }
 */
extern bool isButtonPressed(unsigned int buttons);

/**
 * Whether player 1 has just let go of a button: up now, and down the frame before.
 *
 * buttons: as isButtonPressed. A pad unplugged while a button is down lets go of nothing. No chip.
 *
 * Cost: about 300 cycles.
 *
 * Example: if (isButtonReleased(BUTTON_A)) { shoot(charge); }
 */
extern bool isButtonReleased(unsigned int buttons);

/**
 * isButtonDown of any player.
 *
 * player: 1 to GAME_PLAYERS_MAX, counting the devices with buttons, port 1's first and a multitap's in order; with
 * no device for it, false. No chip.
 *
 * Cost: about 300 cycles, and more for a later player.
 *
 * Example: if (isPlayerButtonDown(2, BUTTON_UP)) { paddle2--; }
 */
extern bool isPlayerButtonDown(int player, unsigned int buttons);

/**
 * isButtonPressed of any player: player and buttons as isPlayerButtonDown.
 *
 * Cost: about 300 cycles. No chip.
 *
 * Example: if (isPlayerButtonPressed(2, BUTTON_START)) { players = 2; }
 */
extern bool isPlayerButtonPressed(int player, unsigned int buttons);

/**
 * Whether a player has a device with buttons: player as isPlayerButtonDown.
 *
 * Cost: about 200 cycles. No chip.
 *
 * Example: const int players = isPlayerConnected(2) ? 2 : 1;
 */
extern bool isPlayerConnected(int player);

/*
 * Sounds.
 *
 * Janus's 68000 sound driver plays them, so a program with sound embeds it, with the 68000's toolchain:
 * saturn_add_sound_driver(<program>) (without it, the link stops at janus_sound_driver_m68k).
 */

// A sound satasset converted (saturn_add_asset's FORMAT pcm): SOUND_ASSET(engine, ENGINE).
typedef struct SoundAsset {
	const void *data;
	uint32_t samples;
	uint16_t fns;
	uint8_t octave;
	uint8_t bits;
} SoundAsset;

#define SOUND_ASSET(symbol, SYMBOL)                                                                        \
	{ .data = (symbol), .samples = SYMBOL##_SAMPLES, .fns = SYMBOL##_FNS, .octave = SYMBOL##_OCT,      \
	  .bits = SYMBOL##_BITS }

// A loaded sound. The fields are the layer's.
typedef struct Sound {
	uint32_t address;
	uint32_t length;
	uint32_t ring;
	short fns;
	signed char octave;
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
 * Example:
 *
 *     #include "jump.h"
 *     static const SoundAsset jump_asset = SOUND_ASSET(jump, JUMP);
 *     const Sound jump_sound = loadSound(&jump_asset);
 */
extern Sound loadSound(const SoundAsset *asset);

/**
 * Plays a sound once, at full volume, in the centre.
 *
 * sound: from loadSound, at the rate it was recorded at. Played again before its end, it starts over. Each sound
 * takes one of the SCSP's slots while it plays, GAME_SOUND_SLOTS of them less the music's, and an assert stops one
 * more sound at once. Its end is worked out from its length, so its slot is free up to 5 frames after it. The
 * 68000's driver keys it on.
 *
 * Cost: about 4,000 cycles, with 18 accesses to the sound RAM; more when the driver has 15 commands waiting, as it
 * waits for them.
 *
 * Example: playSound(engine);
 */
extern void playSound(Sound sound);

/**
 * Plays a sound with a volume and a place, once or over and over.
 *
 * volume: 0 to GAME_VOLUME_MAX, the loudest; a step down is about 0.4 dB (the slot's TL, ST-077-R2, p. 72). pan:
 * -GAME_PAN_MAX (the left) to GAME_PAN_MAX (the right), 0 the centre; a step takes 3 dB off the other side (DIPAN,
 * p. 86). loop: from its end it goes back to its first sample, until stopSound; its last sample must be its first
 * again (p. 38). The rest as playSound.
 *
 * Cost: playSound's.
 *
 * Example: playSoundEx(engine, 180, -5, true);
 */
extern void playSoundEx(Sound sound, int volume, int pan, bool loop);

/**
 * Stops a sound, if it plays: its slot is keyed off and free.
 *
 * sound: from loadSound.
 *
 * Cost: as playSound's when it has played, else about 400 cycles.
 *
 * Example: stopSound(engine);
 */
extern void stopSound(Sound sound);

/**
 * Whether a sound still plays, by its length, up to 5 frames after its end; a looped one does until stopSound.
 *
 * sound: from loadSound. No chip.
 *
 * Cost: about 400 cycles.
 *
 * Example: if (!isSoundPlaying(voice)) { playSound(next); }
 */
extern bool isSoundPlaying(Sound sound);

/**
 * Stops and forgets every sound and all the music, and frees the sound RAM: for a game that loads each level's.
 *
 * The 68000's driver starts again. A sound or a song loaded before isn't valid any more.
 *
 * Cost: the driver's copy into sound RAM, as the first loadSound.
 *
 * Example: unloadSounds(); boss_sound = loadSound(&boss_asset);
 */
extern void unloadSounds(void);

__END_DECLS

#endif /* !_GAME2D_H_ */
