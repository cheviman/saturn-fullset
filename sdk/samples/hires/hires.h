/**
 *    Name:         hires.h
 *    Description:  The high-resolution sample's numbers (#417), read by main.c and by hires.py, which parses these
 *                  #define lines: one place for both. The scene (a floor of tiled quads to the horizon, two walls,
 *                  arches overhead and small pyramids), its camera, its textures' colours, the boxes over it and
 *                  the record the program leaves for the load measurement, and the text it shows on the console.
 *    Version:      0.1.3
 *    Created:      03-12-2026
 *    Modified:     16-12-2026 (0.1.3: frames counted from power on with the console drive's boot, #832),
 *                  03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef HIRES_H
#define HIRES_H

// The discs (CMakeLists.txt): HIRES_CASE picks one. The three high-resolution ones draw the scene at 704 x 224 into
// the VDP1's 8-bit frame buffer: with the boxes translucent (the VDP2 blends them), opaque (the control: the boxes'
// colour calculation left off), or without the boxes. The two low ones draw it at 352 x 224 into the 16-bit frame
// buffer: with the boxes as VDP1 polygons drawn with half-transparency (the other control), or without them.
#define HIRES_CASE_TRANSLUCENT 0
#define HIRES_CASE_OPAQUE 1
#define HIRES_CASE_BARE 2
#define HIRES_CASE_LOW 3
#define HIRES_CASE_LOW_BARE 4

// The two screens: 704 dots is Hi-Res graphic B and 352 Normal graphic B (TVMD HRESO 011B and 001B, ST-058-R2
// p. 16), on the same TV line, so a dot at 352 is two at 704 and the scene and the boxes are in the same places on
// both. 224 lines, no interlace.
#define HIRES_WIDTH 704
#define HIRES_LOW_WIDTH 352
#define HIRES_HEIGHT 224
#define HIRES_LOW_SCALE 2

// The projection: 90 degrees, libmic3d's view distance half of 352 (its unit width in both modes, #111), 176 units;
// the far level is libmic3d's furthest, 3, the far plane at 8 times that, 1408 units, which the scene's end stays
// inside; the near level its default.
#define HIRES_FOV_ANGLE 0x4000
#define HIRES_NEAR_LEVEL 7
#define HIRES_FAR_LEVEL 3
#define HIRES_SORT_LIST_COUNT 64

// The camera: 48 units over the floor at its near edge, looking down -Z, the target HIRES_TARGET_DISTANCE in front
// (viewer's view.h says why that distance); with libmic3d's negated screen Y an up vector of -Y draws +Y up.
#define HIRES_CAMERA_X 0
#define HIRES_CAMERA_Y 48
#define HIRES_CAMERA_Z 0
#define HIRES_TARGET_DISTANCE 100
#define HIRES_UP_X 0
#define HIRES_UP_Y -1
#define HIRES_UP_Z 0

// The floor: HIRES_FLOOR_COLUMNS x HIRES_FLOOR_ROWS tiles of HIRES_TILE units at y 0, from z HIRES_FLOOR_NEAR to the
// far end, x from -HIRES_HALF_WIDTH. Drawn as two meshes of HIRES_FLOOR_ROWS / 2 rows each: libmic3d takes at most
// CONFIG_MIC3D_POINTS_COUNT (512) points a mesh, and the whole floor has 17 x 41.
#define HIRES_TILE 32
#define HIRES_FLOOR_COLUMNS 16
#define HIRES_FLOOR_ROWS 40
#define HIRES_FLOOR_NEAR -16
#define HIRES_HALF_WIDTH 256

// The walls: at x -HIRES_HALF_WIDTH and +HIRES_HALF_WIDTH, the floor's rows long and HIRES_WALL_ROWS tiles high.
#define HIRES_WALL_ROWS 4

// The arches: HIRES_ARCHES of them over the floor, the first at z HIRES_ARCH_FIRST and one every HIRES_ARCH_GAP
// units further, each a half ring from wall to wall springing at the walls' top (y HIRES_ARCH_SPRING), outer radius
// HIRES_HALF_WIDTH and inner HIRES_ARCH_INNER, cut in HIRES_ARCH_SEGMENTS quads, its underside HIRES_ARCH_DEPTH
// deep.
#define HIRES_ARCHES 10
#define HIRES_ARCH_FIRST -96
#define HIRES_ARCH_GAP 128
#define HIRES_ARCH_SPRING 128
#define HIRES_ARCH_INNER 224
#define HIRES_ARCH_SEGMENTS 12
#define HIRES_ARCH_DEPTH 32

// The pyramids: two rows of HIRES_PYRAMIDS / 2, at x -HIRES_PYRAMID_X and +HIRES_PYRAMID_X, the first at z
// HIRES_PYRAMID_FIRST and one every HIRES_PYRAMID_GAP further; a base HIRES_PYRAMID_BASE wide, HIRES_PYRAMID_HEIGHT
// high, four faces of plain colour.
#define HIRES_PYRAMIDS 12
#define HIRES_PYRAMID_X 128
#define HIRES_PYRAMID_FIRST -160
#define HIRES_PYRAMID_GAP 192
#define HIRES_PYRAMID_BASE 32
#define HIRES_PYRAMID_HEIGHT 40

// The textures: 16 x 16 dots, one for the floor, the walls and the arches; each dot one of four colours of its
// texture's set, so what is behind a box has edges and colours to show. Its colour code is the set's first plus
// main.c's pattern; at 704 dots that code is the dot (colour mode 4, 256 colours), at 352 its colour as an RGB
// word (colour mode 5).
#define HIRES_TEXTURE_SIZE 16
#define HIRES_TEXTURES 3
#define HIRES_TEXTURE_FLOOR 0
#define HIRES_TEXTURE_WALL 1
#define HIRES_TEXTURE_ARCH 2
#define HIRES_SET_COLOURS 4
#define HIRES_CODE_FLOOR 1
#define HIRES_CODE_WALL 5
#define HIRES_CODE_ARCH 9
#define HIRES_CODE_PYRAMID 13
#define HIRES_CODES 17

// The scene's colours, RGB555 channels (0 to 31), code by code from 1 (code 0 is not drawn): the floor's stone,
// light and dark, and its grout; the walls' bricks and mortar; the arches' stripes; the pyramids' four faces.
#define HIRES_COLOUR_1 18, 16, 12
#define HIRES_COLOUR_2 12, 10, 8
#define HIRES_COLOUR_3 22, 20, 16
#define HIRES_COLOUR_4 4, 4, 4
#define HIRES_COLOUR_5 24, 8, 4
#define HIRES_COLOUR_6 18, 6, 2
#define HIRES_COLOUR_7 28, 14, 8
#define HIRES_COLOUR_8 20, 20, 18
#define HIRES_COLOUR_9 6, 12, 26
#define HIRES_COLOUR_10 26, 26, 30
#define HIRES_COLOUR_11 2, 6, 16
#define HIRES_COLOUR_12 14, 20, 30
#define HIRES_COLOUR_13 30, 28, 6
#define HIRES_COLOUR_14 24, 20, 2
#define HIRES_COLOUR_15 16, 12, 0
#define HIRES_COLOUR_16 10, 8, 0

// The back screen: the sky where nothing is drawn.
#define HIRES_BACK_R 2
#define HIRES_BACK_G 4
#define HIRES_BACK_B 10

// The priority numbers (PRINA, PRISA, ST-058-R2 pp. 225, 209): the boxes' plane over the sprite, so a box is the top
// image and the scene, or the back screen, the second.
#define HIRES_SPRITE_PRIORITY 4
#define HIRES_BOX_PRIORITY 6

// The boxes, in 704-dot coordinates: left, top, width, height, and the colour of each, RGB555. Box 0 is striped
// across, HIRES_STRIPE dots a stripe, its colour and its stripe colour taking turns from its left; the others are
// one colour. Their edges are on 8-dot cells (the plane's cells, ST-058-R2 4.3, p. 53), and they lie in x
// [HIRES_PAGE_REPEAT, 512): a cell plane's page is 64 x 64 cells, 512 x 512 dots, and the screen's 704 dots show its
// first 192 again after 512 (the 2D layer's scroll_plane.h). At 352 every x is half.
#define HIRES_BOXES 3
#define HIRES_BOX_FIELDS 7
#define HIRES_PAGE_REPEAT 192
#define HIRES_STRIPE 8
#define HIRES_BOX_0 304, 40, 96, 160, 30, 30, 30
#define HIRES_BOX_0_STRIPE 31, 4, 8
// Box 0's width over HIRES_STRIPE: the 352-dot disc draws it as a polygon a stripe.
#define HIRES_BOX_0_STRIPES 12
#define HIRES_BOX_1 432, 96, 72, 80, 4, 30, 6
#define HIRES_BOX_2 200, 64, 72, 80, 31, 18, 2

// The blend, the same in both modes where both apply, half and half:
// - at 704, the VDP2's colour calculation of the boxes' plane by the top image's ratio (CCCTL CCRTMD 0, CCMD 0,
//   ST-058-R2 p. 241): a ratio of 15 is top image : second image = 16 : 16 (the appendix's table of CCRNA, p. 384;
//   p. 243 gives each step as 1/32). The VDP1 can't blend here: the manual rules colour calculation out at 8
//   bits per pixel, that is the high resolution mode and rotation 8 (ST-013-R3 section 6.3, p. 93; chapter 9,
//   p. 157: replacement is the only option).
// - at 352, the VDP1's half-transparency (CMDPMOD colour calculation 3, ST-013-R3 p. 94): half the sum of the
//   polygon's colour and the frame buffer's, both RGB codes (p. 93), only over a frame buffer dot whose MSB is 1:
//   when the MSB is 0, replacement is done instead (p. 94), so where no polygon is behind a box it is opaque there.
//? Which of the VDP2's colour calculations the high-resolution modes keep is Table 12.1 (p. 236), which our copy of
//? the manual doesn't have: the extended calculation isn't one of them (p. 241), the normal one is taken to be.
#define HIRES_CC_RATIO 15
#define HIRES_CC_TOP_WEIGHT 16
#define HIRES_CC_STEPS 32

// The record main.c keeps for the load (hires.py reads it from the dump's VDP2 VRAM): HIRES_RECORD_DONE once the
// scene is set up, the frames drawn so far, the commands libmic3d gave the VDP1 in the last frame
// (render_cmdt_count_get), and the frames drawn in the last window of HIRES_TEXT_FIELDS fields or more with its
// fields, which the screen shows. At the end of VRAM-B0 (offsets from the start of VDP2 VRAM, as the emulator's dump
// is), in bytes the plane is told to keep (plane_layer_config_t.reserved): VRAM-B1's top 16 KB are dbgio's.
#define HIRES_RECORD_OFFSET 0x5E000
#define HIRES_RECORD_BANK 2
#define HIRES_RECORD_RESERVE 0x2000
#define HIRES_RECORD_DONE 0x48495245
#define HIRES_RECORD_WORDS 5
#define HIRES_W_DONE 0
#define HIRES_W_FRAMES 1
#define HIRES_W_POLYGONS 2
#define HIRES_W_WINDOW_FRAMES 3
#define HIRES_W_WINDOW_FIELDS 4

// The load on the screen, for the console, where no dump is read (#417's other half): dbgio's text on NBG3 at
// priority 7, over the scene and the boxes, on its first row of 8-line cells, the boxes' tops being lower
// (HIRES_BOX_*'s second number). At the first frame past every HIRES_TEXT_FIELDS fields (a V-blank-in each) it shows
// the polygons of the last frame and the frames drawn in the fields since the last time; hires.py leaves its lines
// out of the comparison of the discs, whose numbers differ.
#define HIRES_TEXT_ROW 1
#define HIRES_TEXT_COL 2
#define HIRES_TEXT_LINES 8
#define HIRES_TEXT_FIELDS 60
// The colour behind the text (dbgio_vdp2_background_set, #445), RGB555.
#define HIRES_TEXT_BACKGROUND 0, 0, 0

// The frames hires.py runs: an SDK disc's program starts near frame 855, and the scene doesn't move, so any frame
// after it is the same; the load is the frames drawn between the two.
#define HIRES_FRAMES 1380
#define HIRES_FRAMES_LATER 2580

#endif /* !HIRES_H */
