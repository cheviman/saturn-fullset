<!--
	Name:         game2d.md
	Description:  libgame2d's calls, one line each, to find the one a task needs (#52); drafted from the headers by the
	              local worker and read against them
	Version:      0.1.2
	Created:      17-12-2026
	Modified:     24-12-2026 (0.1.2: startLoading, #914), 22-12-2026 (0.1.1: setRotationMapOutside, #857), 17-12-2026
	Author:       Sebastian Toyos
-->

# libgame2d: the calls

From `game2d/game2d.h` under `<Janus>/sh2eb-elf/include/`. This page finds the call; **the header is the reference** for
using it (its limits, its cost, which chip it touches, and what it asserts on).

## Screen & Limits (macros/types)
- `GAME_WIDTH` / `GAME_HEIGHT` — 320 x 224, not interlaced, NTSC and PAL.
- `GAME_COMMANDS_MAX` — 2044 VDP1 commands per frame; past it, assert.
- `GAME_DEPTH` — 0x8000; the depth libgame2d draws at in liblayer2d's list.
- `GAME_RADIUS_MAX` — 1023; the largest circle radius.
- `GAME_TEXT_COLORS_MAX` — 16 text colours per frame; past it, assert.
- `GAME_SPRITE_PALETTES_MAX` / `GAME_SPRITE_PALETTE_SIZE` — 4 sprite palettes of 256 colours; past 4, assert.
- `GAME_PLAYERS_MAX` — 12; a multitap on both ports.
- `GAME_SOUND_SLOTS` — 32 SCSP slots less the music's voices; past it, assert.
- `GAME_VOLUME_MAX` / `GAME_PAN_MAX` — 255 / 15; louder or further stops on assert.
- `GAME_TILE_MAPS_MAX` — 4 tile maps (NBG0–NBG3); past it, assert.

## Colours
- `Color` — unsigned short; VDP1/VDP2 RGB word, bit 15 set.
- `COLOR_OPAQUE` — 0x8000, the bit VDP1 wants set.
- `COLOR_RGB(r, g, b)` — builds a colour, channels 0–31.
- `COLOR_BLACK`, `COLOR_GRAY`, `COLOR_WHITE`, `COLOR_RED`, `COLOR_ORANGE`, `COLOR_YELLOW`, `COLOR_GREEN`, `COLOR_CYAN`, `COLOR_BLUE`, `COLOR_MAGENTA` — named colours.

## Frame
- `initGame()` — starts the layer; sets display, colour RAM, VRAM, pads, font, opens first frame. Up to 3 fields, once.
- `endFrame()` — closes VDP1 list, shows frame, reads pads, opens next frame. Waits for VDP1; runs at 60 fps (50 PAL). Past limits: assert.
- `FrameSync` — `FRAME_SYNC_LIST` (default) or `FRAME_SYNC_FIELD` (1-cycle mode).
- `setFrameSync(FrameSync sync)` — chooses how endFrame shows frames from the next one on. Up to 2 fields, once.
- `getFrameCount()` — frames ended since initGame; wraps at 2^32. No chip; ~work RAM read.
- `clearBackground(Color color)` — sets the colour behind everything; VDP2 back screen. No command/dots; write to VDP2 VRAM on change.
- `clearBackgroundGradient(Color top, Color bottom)` — vertical gradient background; VDP2 back screen line mode. ~3,000 cycles in blank.

## Camera
- `Camera` — struct { int x, y; }, world point at screen top-left.
- `beginCamera(Camera camera)` — shifts draw calls by camera offset; culls off-screen. No chip; 2 subtractions per draw call. Assert on double-begin or left-on at endFrame.
- `endCamera()` — restores screen coordinates. No chip; 1 work RAM write.

## Shapes
- `drawRectangle(int x, int y, int width, int height, Color color)` — filled rectangle; VDP1 polygon. 1 command, w×h dots, ~500 cycles. 0 width/height draws nothing.
- `drawLine(int x0, int y0, int x1, int y1, Color color)` — 1-dot line; VDP1 line. 1 command, ~500 cycles. Ends outside −1024..1023 assert unless fully off-screen.
- `drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color color)`, `drawQuad(…, int x3, int y3, Color color)` — filled; VDP1 polygon, corners in order round it. 1 command, ~360 cycles. Corners outside −1024..1023 assert unless fully off-screen.
- `drawCircle(int x, int y, int radius, Color color)` — filled circle; VDP1 polygons (level/upright edges). 1–131 commands, ~600–61,300 cycles. Radius > `GAME_RADIUS_MAX` asserts.

## Text
- `Font` — struct from `loadFont`; holds VDP1 VRAM offsets for glyphs and colour table.
- `drawText(const char *text, int x, int y, Color color)` — built-in 8×8 ASCII font; VDP1 sprite per char. 1 command, 64 dots, ~800 cycles/char on screen. Off-screen chars add no command. >16 colours asserts.
- `measureText(const char *text)` — width of longest line in dots (8/char). No chip; ~300 cycles/char.
- `loadFont(const struct text_font *font, const uint16_t *palette, int spacing)` — loads custom font into VDP1 VRAM. Assert if it doesn't fit.
- `loadFontCache(const struct text_font *font, const uint16_t *palette, int spacing, int characters)` — a font too large for VDP1 VRAM (Japanese): the glyphs stay in work RAM, VDP1 VRAM holds `characters` of them. More different characters in a frame: assert in `drawTextFont`.
- `unloadFont(Font font)` — frees font's VDP1 VRAM. Assert if not loaded or used this frame.
- `drawTextFont(Font font, const char *text, int x, int y)` — draws text in custom font, from `loadFont` or `loadFontCache`; VDP1 sprite per glyph. Cost like `drawText`. True; false only in `FRAME_SYNC_FIELD` when a `loadFontCache` can't hold this frame's characters and the one before's (drawn the next frame).

## Sprites
- `SpriteAsset` — struct describing a satasset sheet (data, palette, frame size, bpp, etc.).
- `SPRITE_ASSET(symbol, SYMBOL)` / `SPRITE_ASSET_RGB(symbol, SYMBOL)` — macros to build a `SpriteAsset`.
- `Sprite` — struct from `loadSprite`; holds VDP1 VRAM offset, palette, dimensions.
- `Flip` — `FLIP_NONE`, `FLIP_HORIZONTAL`, `FLIP_VERTICAL`, `FLIP_BOTH`.
- `loadSprite(const SpriteAsset *asset)` — loads sprite frames into VDP1 VRAM; colours to VDP1 VRAM or colour RAM. Assert if doesn't fit.
- `unloadSprite(Sprite sprite)` — frees sprite's VDP1 VRAM and colours. Assert if not loaded or used this frame.
- `drawSprite(Sprite sprite, int x, int y)` — draws first frame at native size; VDP1 normal sprite. 1 command, w×h dots, ~700 cycles.
- `drawSpriteFrame(Sprite sprite, int frame, int x, int y, Flip flip)` — draws a specific frame, flipped. Cost like `drawSprite`. Assert on bad frame.
- `drawSpriteScaled(Sprite sprite, int frame, int x, int y, int width, int height, Flip flip)` — draws frame at custom size; VDP1 scaled sprite. 1 command, ~700 cycles.
- `GAME_TURN` / `GAME_SCALE_ONE` — 65536 (full turn) / 256 (native size).
- `drawSpriteRotated(Sprite sprite, int frame, int x, int y, int angle, int scale, Flip flip)` — draws frame rotated/scaled about centre; VDP1 distorted sprite. 1 command, ~1,500 cycles. Scale ≤0 asserts.
- `GAME_BLEND_RATIOS` — 8; max blended sprites per frame.
- `drawSpriteBlend(Sprite sprite, int frame, int x, int y, int share, Flip flip)` — draws frame blended with background; VDP2 colour calculation. sprite8 only; >7 per frame asserts. Cost like `drawSprite` + ~300 cycles.

## Buttons
- `BUTTON_RIGHT`, `BUTTON_LEFT`, `BUTTON_DOWN`, `BUTTON_UP`, `BUTTON_START`, `BUTTON_A`, `BUTTON_B`, `BUTTON_C`, `BUTTON_R`, `BUTTON_X`, `BUTTON_Y`, `BUTTON_Z`, `BUTTON_L` — Saturn pad buttons.
- `BUTTON_MOUSE_LEFT`, `BUTTON_MOUSE_RIGHT`, `BUTTON_MOUSE_MIDDLE`, `BUTTON_TRIGGER` — other device buttons.
- `isButtonDown(unsigned int buttons)` — whether player 1 holds any of the buttons. ~100 cycles; no chip.
- `isButtonPressed(unsigned int buttons)` — whether player 1 just pressed. ~100 cycles; no chip.
- `isButtonReleased(unsigned int buttons)` — whether player 1 just released. ~100 cycles; no chip.
- `isPlayerButtonDown(int player, unsigned int buttons)` — same for any player 1–12. ~100 cycles; no chip.
- `isPlayerButtonPressed(int player, unsigned int buttons)` — press for any player. ~100 cycles; no chip.
- `isPlayerConnected(int player)` — whether player has a device. ~100 cycles; no chip.

## Sounds
- `SoundAsset` — struct describing a satasset PCM sound (data, samples, fns, octave, bits).
- `SOUND_ASSET(symbol, SYMBOL)` — macro to build a `SoundAsset`.
- `Sound` — struct from `loadSound`; holds sound RAM address, length, ring, fns, octave, bits8.
- `loadSound(const SoundAsset *asset)` — loads sound into SCSP sound RAM; starts 68000 driver on first call. Assert if doesn't fit.
- `playSound(Sound sound)` — plays once at full volume, centre. ~1,200 cycles; 18 sound RAM accesses. Assert if no slot.
- `playSoundEx(Sound sound, int volume, int pan, bool loop)` — plays with volume (0–255), pan (−15–15), loop. Cost like `playSound`. Assert on out-of-range.
- `stopSound(Sound sound)` — stops a playing sound; frees its slot. ~100 cycles if not playing.
- `isSoundPlaying(Sound sound)` — whether sound still plays (up to 5 frames after end). ~100 cycles; no chip.
- `unloadSounds(void)` — stops all sounds/music, frees sound RAM, restarts driver. Cost like first `loadSound`.

## Music
- `MusicAsset` — struct describing a satasset song (data, size).
- `MUSIC_ASSET(symbol, SYMBOL)` — macro to build a `MusicAsset`.
- `Music` — struct from `loadMusic`; holds sound RAM address, size, voices, tracks.
- `loadMusic(const MusicAsset *asset)` — loads song into sound RAM. Assert if doesn't fit or if a sound plays on a slot the music needs.
- `playMusic(Music music, bool loop)` — plays song from start; stops previous. Cost like `playSound`.
- `stopMusic(void)` — stops music; notes end as instruments do. Cost like `playSound`.

## Animations
- `Animation` — struct { first, count, ticks, loop, elapsed, steps }; game fills first four, elapsed is layer's. With `steps` (count of them), frames in any order each with its own length, `ticks` not read.
- `AnimationStep` — struct { frame, end }; end = game frames from the animation's start to the step's end. `saturn_add_asset(... FORMAT animation)` writes them from an Aseprite sprite's tags: `Animation walk = hero_moves[HERO_MOVES_WALK];`.
- `updateAnimation(Animation *animation)` — advances animation by one game frame. ~100 cycles; no chip. Assert on count/ticks = 0.
- `resetAnimation(Animation *animation)` — resets to start. ~100 cycles; no chip.
- `getAnimationFrame(const Animation *animation)` — returns current sheet frame. ~100 cycles; no chip.
- `isAnimationOver(const Animation *animation)` — whether non-looping animation finished. ~100 cycles; no chip.
- `drawAnimation(Sprite sprite, const Animation *animation, int x, int y, Flip flip)` — draws current frame of animation. Cost like `drawSpriteFrame` + `getAnimationFrame`.

## Tile Maps
- `TileMapAsset` — struct describing a satasset tile map (tiles, map, palettes, dimensions, bpp). satasset's header for symbol `level` declares `level`, `level_map`, `level_palette` and `LEVEL_*` macros: name the `TileMap` otherwise (`level_layer`), or it is "conflicting types" (#855).
- `TILE_MAP_ASSET(symbol, SYMBOL)` — macro to build a `TileMapAsset`.
- `TILE_MAP_ASSET_NAMED(symbol, SYMBOL, name, NAME)` — the same for a map of `saturn_add_asset(... MAPS name picture.png)`: another picture over `symbol`'s tiles, in VRAM once.
- `TileMap` — struct from `loadTileMap`; holds plane index, width, height, unloads counter.
- `GAME_NO_TILE` — −1; returned by `getTile` outside the map.
- `loadTileMap(const TileMapAsset *asset)` — loads tile map into VDP2 VRAM and colour RAM. Up to 4; assert past that. Display off 2 fields + redraw. Assets with the same `tiles` array have it in VRAM once.
- `unloadTileMaps(void)` — frees all tile maps; invalidates them. Up to 1 field.
- `setTileMapFront(TileMap map, bool front)` — puts map over/under sprites. ~200 cycles; no command/dots. Assert on 3rd front map.
- `GAME_LINE_SCROLL_LINES` — 224; lines in a line-scroll table.
- `setTileMapLineScroll(TileMap map, const int *offsets)` — per-line horizontal scroll (waves, heat). NBG0/NBG1 only; assert on others. ~2,000 cycles + VRAM write in blank.
- `setTileMapMosaic(TileMap map, int size)` — block mosaic effect (1–16 dots). ~200 cycles; no command/dots. Assert on conflicting size.
- `GAME_BLEND_NONE` — 32; no blending.
- `setTileMapBlend(TileMap map, int share)` — blends map with what's under (0–31). ~300 cycles; no command/dots.
- `ScreenWindow` — `SCREEN_WINDOW_0`, `SCREEN_WINDOW_1`.
- `WindowShow` — `WINDOW_SHOWS_ALL`, `WINDOW_SHOWS_INSIDE`, `WINDOW_SHOWS_OUTSIDE`.
- `WindowSpan` — struct { int x, width; }, one line's span.
- `setWindow(ScreenWindow window, int x, int y, int width, int height)` — makes a window a rectangle. ~200 cycles; no command/dots. Assert on off-screen.
- `setWindowLines(ScreenWindow window, int y, int count, const WindowSpan *spans)` — makes a window per-line spans. ~10 cycles/line + VRAM write in blank.
- `setTileMapWindow(TileMap map, ScreenWindow window, WindowShow show)` — shows map inside/outside/ignoring a window. ~200 cycles; no command/dots. One window per map.
- `drawTileMap(TileMap map, int x, int y)` — draws map on screen; VDP2 scroll plane. No command/dots; ~900 cycles + VRAM writes when scrolled. Assert on double-draw or >32,767 offset.
- `getTile(TileMap map, int x, int y)` — returns tile number at a dot, or `GAME_NO_TILE`. ~300 cycles; no chip.

## Rotation Map
- `GAME_FLOOR_FOCAL` — `GAME_WIDTH / 2`; focal distance for floor perspective.
- `RotationMap` — struct from `loadRotationMap`; holds width, height, unloads counter.
- `loadRotationMap(const TileMapAsset *asset)` — loads map onto RBG0 rotation screen. One at a time; assert on second. Display off 2 fields.
- `MapOutside` — `MAP_OUTSIDE_REPEAT`, `MAP_OUTSIDE_TRANSPARENT`: what the rotation map shows past its sides.
- `setRotationMapOutside(RotationMap map, MapOutside outside)` — the map repeats (as loaded) or is transparent past its sides; transparent only for a map of 512×512 or 2048×2048 dots (assert). One register.
- `unloadRotationMap(void)` — frees rotation map; tile maps may reclaim VRAM-A. 1 field.
- `drawRotationMap(RotationMap map, int x, int y, int angle, int scale)` — draws rotated/scaled map on rotation screen. ~2,000 cycles in blank. Scale <3 asserts.
- `drawRotationFloor(RotationMap map, int x, int y, int heading, int height, int horizon)` — draws map as perspective floor. ~20,000 cycles in blank. Height 1–127, horizon 0–222.

## Collisions
- `Rectangle` — struct { int x, y, width, height; }.
- `checkCollisionRectangles(Rectangle a, Rectangle b)` — whether two rectangles share a dot. ~100 cycles; no chip.
- `checkCollisionCircles(int x0, int y0, int radius0, int x1, int y1, int radius1)` — whether two circles collide. ~100 cycles; no chip. Assert on negative radius.
- `checkCollisionCircleRectangle(int x, int y, int radius, Rectangle rectangle)` — whether circle and rectangle share a dot. ~100 cycles; no chip. Assert on negative radius.
- `checkCollisionPoint(int x, int y, Rectangle rectangle)` — whether a dot is in a rectangle. ~100 cycles; no chip.

## Input Actions
- `GAME_ACTIONS_MAX` — 32; max bindable actions.
- `bindAction(int action, int player, unsigned int buttons)` — binds buttons to an action for a player. Assert on out-of-range.
- `isActionDown(int action)` — whether any bound button is down. ~200 cycles; no chip. Assert on unbound action.
- `isActionPressed(int action)` — whether an action just began. ~200 cycles; no chip.
- `isActionReleased(int action)` — whether an action just ended. ~200 cycles; no chip.

## Loading screens
- `loadingMapScroll(piece, TileMap map, int x, int y, int fields)` — a piece: the map goes x, y dots every fields fields.
- `loadingMapBlink(piece, map, fields)`, `loadingSpritesBlink(piece, fields)` — a map, or all the frame's text and sprites, blink.
- `loadingMapColors(piece, map, palette, first, count, fields)`, `loadingSpriteColors(piece, Sprite, first, count, fields)` — colours of a palette turn; sprites of 256 colours only.
- `startLoading(struct loading_piece *pieces, int count)` — after endFrame: the last frame moves by itself through a blocking load (`<loading.h>`).
- `stopLoading(void)` — gives the frame back. `loadTileMap` goes after it: it turns the display off.

## Scenes
- `Scene` — struct { enter, update, draw, leave }; function pointers, enter/leave may be 0.
- `runScenes(const Scene *first)` — runs game loop: update, draw, endFrame per frame. Never returns.
- `setScene(const Scene *scene)` — switches scene at frame end: calls leave, then enter. Assert on scene without update/draw.
