/**
 *    Name:         main.c
 *    Description:  The high-resolution sample (#417): a scene of textured polygons in depth drawn by libmic3d at
 *                  704 x 224 (a floor of tiled quads to the horizon, two walls, arches overhead, small pyramids)
 *                  with translucent boxes over it. At 704 dots the VDP1 draws into its 8-bit frame buffer, where it
 *                  can only replace, so the boxes are a cell plane, NBG0, over the sprite, and the VDP2's colour
 *                  calculation blends each box half and half with the scene under it. HIRES_CASE (hires.h) picks
 *                  the disc: translucent, the control with the plane's colour calculation off (opaque boxes), the
 *                  scene without boxes, and at 352 x 224 the same scene with the boxes as VDP1 polygons drawn with
 *                  half-transparency, and without them. The program counts the frames it draws and the polygons
 *                  of each in a record in VDP2 VRAM, which hires.py reads for the load, and shows them on the
 *                  screen with dbgio for the console, where no dump is read.
 *    Version:      0.1.4
 *    Created:      03-12-2026
 *    Modified:     24-12-2026 (0.1.5: the variable interval, #417);
 *                  22-12-2026 (0.1.3: the workarea has no z_values, #955);
 *                  03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why the boxes are a plane and not VDP1 sprites with the sprite's colour calculation, as #417 first asked: the
 *    VDP2 blends "the top image and the second image" (ST-058-R2 12.1, p. 234), which are two screens, so a sprite
 *    dot blends with the screen under the sprite layer, never with another VDP1 dot: the box's dot has taken the
 *    polygon's place in the frame buffer before the VDP2 reads it (#69 found the same). With the boxes on NBG0, the
 *    scene is the second image under each of them. docs/decisions.md has the decision.
 */

#include <assert.h>

#include <janus.h>
#include <mic3d.h>
#include <scroll_plane.h>
#include <sprite_format.h>
#include "hires.h"

#ifndef HIRES_CASE
#define HIRES_CASE HIRES_CASE_TRANSLUCENT
#endif

// The 704-dot discs, and the ones with boxes on the plane or as VDP1 polygons.
#define HIGH (HIRES_CASE <= HIRES_CASE_BARE)
#define PLANE_BOXES ((HIRES_CASE == HIRES_CASE_TRANSLUCENT) || (HIRES_CASE == HIRES_CASE_OPAQUE))
#define POLYGON_BOXES (HIRES_CASE == HIRES_CASE_LOW)

// The back screen's colour word, the last word of bank B1, where the samples keep it (the 2D layer's default config
// keeps that word out of the planes).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

// The textures in VDP1 VRAM: from the start of Janus's default texture partition (vdp1/vram.h), one every
// TEXTURE_STRIDE bytes, room for 16 x 16 dots at 16 bits a dot, the 352-dot discs' (colour mode 5, ST-013-R3 Table
// 6.4, p. 89); the 8-bit ones (colour mode 4) take half.
#define TEXTURE_VRAM 0x10000
#define TEXTURE_STRIDE 0x200
#define TEXTURE_DOTS (HIRES_TEXTURE_SIZE * HIRES_TEXTURE_SIZE)

// Janus's default Gouraud partition (vdp1/vram.h): libmic3d writes CMDGRDA from it even for a face with no Gouraud
// shading, so it is set and left empty (as the viewer sample does).
#define GST_VRAM 0x7BFE0

// CMDCTRL (ST-013-R3 section 6.2, p. 84): the command in bits 3-0, 2 a distorted sprite, 4 a polygon; bits 14-12
// the jump, 1 "jump assign", which libmic3d's lists take (its test's scenes give the same words).
#define CTRL_DISTORTED_SPRITE 0x1002
#define CTRL_POLYGON 0x1004
#define CTRL_POLYGON_ALONE 0x0004
// CMDPMOD (section 6.3, pp. 87-97): ECD (bit 7) and SPD (bit 6) set, as chapter 9 asks of parts with no character
// (p. 157), and kept on the characters, whose codes are never the end code or 0; the colour mode in bits 5-3, 4 a
// 256-colour bank (8 bits a dot) and 5 RGB; the colour calculation in bits 2-0, 3 half-transparency.
#define PMOD_TEXTURE_BANK 0x00E0
#define PMOD_TEXTURE_RGB 0x00E8
#define PMOD_POLYGON 0x00C0
#define PMOD_POLYGON_HALF_TRANSPARENT 0x00C3

// The sprite's colours in colour RAM from entry 0 (CRAOFB SPCAOS 0, ST-058-R2 p. 217); the boxes' palette from
// PLANE_CRAM, the next 256-entry boundary (the 2D layer's PLANE_CRAM_BLOCK). The sprite's dots need 64 codes at
// most (HIRES_CODES), which the type sprite_format picks holds in its dot colour data.
#define SPRITE_CRAM 0
#define SPRITE_COLOURS 64
#define PLANE_CRAM PLANE_CRAM_BLOCK

// The boxes' plane: one page of PLANE_PAGE_CELLS cells each way, every cell a tile of one colour: 0 the transparent
// code, then box 0's colour, its stripe colour, and the other boxes' (palette entries 1 to 4).
#define MAP_CELLS (PLANE_PAGE_CELLS * PLANE_PAGE_CELLS)
#define TILE_WORDS 8
#define TILE_NIBBLES 8
#define PLANE_TILES (HIRES_BOXES + 2)
#define PALETTE_WORDS 16
#define DOT_BOX_0 1
#define DOT_STRIPE 2
#define DOT_BOX_OTHERS 3

// A stripe is a cell, so the cells give it.
static_assert(HIRES_STRIPE == PLANE_CELL_DOTS, "a stripe is one cell of the plane");

// The depth the 352-dot boxes are inserted at: a view-space z 1 unit in front of the eye, past the near plane (0.69,
// libmic3d's default level) and in the first sort list, which is drawn last (sort.c's __sort_iterate goes from the
// deepest list to the first). The boxes go in before the meshes, so they are at the end of that list and drawn after
// everything in it.
#define BOX_DEPTH (-1)

// The meshes: the floor in two halves, the walls, the arches, the pyramids.
#define FLOOR_HALF_ROWS (HIRES_FLOOR_ROWS / 2)
#define FLOOR_POINTS ((HIRES_FLOOR_COLUMNS + 1) * (FLOOR_HALF_ROWS + 1))
#define FLOOR_QUADS (HIRES_FLOOR_COLUMNS * FLOOR_HALF_ROWS)
#define WALL_POINTS ((HIRES_FLOOR_ROWS + 1) * (HIRES_WALL_ROWS + 1))
#define WALL_QUADS (HIRES_FLOOR_ROWS * HIRES_WALL_ROWS)
#define ARCH_RINGS 3
#define ARCH_POINTS ((HIRES_ARCH_SEGMENTS + 1) * ARCH_RINGS)
#define ARCH_QUADS (HIRES_ARCH_SEGMENTS * 2)
#define PYRAMID_POINTS 5
#define PYRAMID_FACES 4
#define MESHES 6

// A half turn of angle_t (65536 a turn, gamemath/angle.h).
#define HALF_TURN 32768

// The console's cursor escape, ESC [ row ; col H, counting from 1, as in the hello sample.
#define STRINGIFY_(x) #x
#define STRINGIFY(x) STRINGIFY_(x)
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// The world matrix every mesh is drawn with: the identity, as the meshes are built in place.
static fix16_mat43_t _world;

// The fields since the start, a V-blank-in each (_field_count), for the frame rate the screen shows.
static volatile uint32_t _fields;

// The work area: one pool per field of workarea_mic3d_t, as the viewer sample has it.
static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;

static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values,
	.screen_points = &_screen_points,
	.sort_singles = &_sort_singles,
	.cmdts = &_cmdts,
	.render_matrices = &_render_matrices,
	.light_matrices = &_light_matrices,
	.colors = &_colors,
	.work = &_work
};

static sort_list_t _sort_lists[HIRES_SORT_LIST_COUNT];
static texture_t _textures[HIRES_TEXTURES];

static fix16_vec3_t _floor_points[2][FLOOR_POINTS];
static polygon_t _floor_polygons[2][FLOOR_QUADS];
static attribute_t _floor_attributes[2][FLOOR_QUADS];
static fix16_vec3_t _wall_points[2][WALL_POINTS];
static polygon_t _wall_polygons[2][WALL_QUADS];
static attribute_t _wall_attributes[2][WALL_QUADS];
static fix16_vec3_t _arch_points[HIRES_ARCHES * ARCH_POINTS];
static polygon_t _arch_polygons[HIRES_ARCHES * ARCH_QUADS];
static attribute_t _arch_attributes[HIRES_ARCHES * ARCH_QUADS];
static fix16_vec3_t _pyramid_points[HIRES_PYRAMIDS * PYRAMID_POINTS];
static polygon_t _pyramid_polygons[HIRES_PYRAMIDS * PYRAMID_FACES];
static attribute_t _pyramid_attributes[HIRES_PYRAMIDS * PYRAMID_FACES];
// libmic3d reads the normals only when it lights a mesh; this program doesn't, so one zero normal a point.
static fix16_vec3_t _normals[FLOOR_POINTS];
static mesh_t _meshes[MESHES];

// The scene's colours by code (hires.h), RGB555.
static const uint8_t _colours[HIRES_CODES][3] = {
	{ 0, 0, 0 },
	{ HIRES_COLOUR_1 }, { HIRES_COLOUR_2 }, { HIRES_COLOUR_3 }, { HIRES_COLOUR_4 },
	{ HIRES_COLOUR_5 }, { HIRES_COLOUR_6 }, { HIRES_COLOUR_7 }, { HIRES_COLOUR_8 },
	{ HIRES_COLOUR_9 }, { HIRES_COLOUR_10 }, { HIRES_COLOUR_11 }, { HIRES_COLOUR_12 },
	{ HIRES_COLOUR_13 }, { HIRES_COLOUR_14 }, { HIRES_COLOUR_15 }, { HIRES_COLOUR_16 }
};

static const uint8_t _text_background[3] = { HIRES_TEXT_BACKGROUND };

#if PLANE_BOXES || POLYGON_BOXES
static const int16_t _boxes[HIRES_BOXES][HIRES_BOX_FIELDS] = {
	{ HIRES_BOX_0 }, { HIRES_BOX_1 }, { HIRES_BOX_2 }
};
static const uint8_t _stripe[3] = { HIRES_BOX_0_STRIPE };
#endif

#if PLANE_BOXES
static uint32_t _tiles[PLANE_TILES * TILE_WORDS];
static plane_cell_t _map[MAP_CELLS];
static uint16_t _box_palette[PALETTE_WORDS];
#endif

#if POLYGON_BOXES
// The boxes as VDP1 polygons, box 0 a polygon a stripe.
#define BOX_POLYGONS (HIRES_BOX_0_STRIPES + HIRES_BOXES - 1)
static vdp1_cmdt_t _box_cmdts[BOX_POLYGONS];
#endif

static void _field_count(void *work);
static void _textures_put(uint16_t bank);
static uint8_t _texel(uint32_t texture, uint32_t x, uint32_t y);
static void _floor_build(uint32_t half, uint16_t bank);
static void _wall_build(uint32_t side, uint16_t bank);
static void _arches_build(uint16_t bank);
static void _pyramids_build(uint16_t bank);
static void _attribute_set(attribute_t *attribute, uint32_t texture, uint16_t bank);
static void _mesh_set(mesh_t *mesh, const fix16_vec3_t *points, uint32_t point_count, const polygon_t *polygons,
    const attribute_t *attributes, uint32_t polygon_count);
static rgb1555_t _colour(const uint8_t *rgb);
#if PLANE_BOXES
static void _boxes_plane_set(void);
#endif
#if POLYGON_BOXES
static void _boxes_polygons_set(void);
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, HIGH ? VDP2_TVMD_HORZ_HIRESO_B : VDP2_TVMD_HORZ_NORMAL_B,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, HIRES_BACK_R, HIRES_BACK_G, HIRES_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);

	// The colour bank the characters' and polygons' codes are added to: what the sprite type puts in the dot's
	// priority and ratio bits for priority register 0, so every dot of the scene takes HIRES_SPRITE_PRIORITY.
	uint16_t bank = 0;

#if HIGH
	// 704 dots: the 8-bit frame buffer (ST-013-R3 Table 4.2, p. 37), palette dots only: modes 0, 1, 2, 3, and 4 are
	// the sole color modes that allow 8 bits/pixel (chapter 9, p. 157).
	env.bpp = VDP1_ENV_BPP_8;
	env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	vdp1_env_set(&env);

	uint16_t palette[HIRES_CODES];

	for (uint32_t i = 0; i < HIRES_CODES; i++) {
		palette[i] = _colour(_colours[i]).raw;
	}

	const uint8_t numbers[1] = { HIRES_SPRITE_PRIORITY };
	// One priority level and one ratio register (the sprite's colour calculation stays off: the plane does the
	// blend), which every type has room for without a bit of the dot.
	const sprite_format_request_t request = { .priorities = 1, .colours = SPRITE_COLOURS, .ratios = 1,
	    .byte_dots = true };
	sprite_format_t format;

	sprite_format_set(&format, &request, numbers, palette, HIRES_CODES, SPRITE_CRAM);
	bank = sprite_format_colour(&format, 0, 0, 0, false);
#else
	// 352 dots: the 16-bit frame buffer, RGB dots beside palette ones; an RGB dot takes its priority from sprite
	// register 0 (PRISA S0PRIN, ST-058-R2 p. 209), as the viewer sample's.
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, HIRES_SPRITE_PRIORITY);
#endif

	// dbgio before the plane: once it is started, liblayer2d plans its planes around NBG3's reads and dbgio's bytes
	// (dbgio_vdp2_default_started, #345).
	// The text's cells are solid: its yellow is weak over the arches' light stripes on a photo of the TV (#445).
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_vdp2_background_set(_colour(_text_background));
	dbgio_dev_font_load();

#if PLANE_BOXES
	_boxes_plane_set();
#endif

	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_field_count, NULL);
#ifndef HIRES_AUTO
	// The list takes the VDP1 more than a field (28.1 ms at 704 dots and 21.6 at 352 on the native): the automatic
	// interval changes the frame buffers at each one, and cuts it before the nearest polygons, its last.
	vdp1_sync_interval_set(-1);
#endif

	mic3d_init(&_workarea);

	_textures_put(bank);
	tlist_set(_textures, HIRES_TEXTURES);

	// The near and far levels are worked out from the view distance the perspective sets, so it goes first, and
	// the sort lists last, as render_sort_depth_set reads both levels (the viewer sample says the same).
	render_perspective_set(HIRES_FOV_ANGLE);
	render_near_level_set(HIRES_NEAR_LEVEL);
	render_far_level_set(HIRES_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, HIRES_SORT_LIST_COUNT);
	gst_set(VDP1_VRAM(GST_VRAM));

	_floor_build(0, bank);
	_floor_build(1, bank);
	_wall_build(0, bank);
	_wall_build(1, bank);
	_arches_build(bank);
	_pyramids_build(bank);

	_mesh_set(&_meshes[0], _floor_points[0], FLOOR_POINTS, _floor_polygons[0], _floor_attributes[0], FLOOR_QUADS);
	_mesh_set(&_meshes[1], _floor_points[1], FLOOR_POINTS, _floor_polygons[1], _floor_attributes[1], FLOOR_QUADS);
	_mesh_set(&_meshes[2], _wall_points[0], WALL_POINTS, _wall_polygons[0], _wall_attributes[0], WALL_QUADS);
	_mesh_set(&_meshes[3], _wall_points[1], WALL_POINTS, _wall_polygons[1], _wall_attributes[1], WALL_QUADS);
	_mesh_set(&_meshes[4], _arch_points, HIRES_ARCHES * ARCH_POINTS, _arch_polygons, _arch_attributes,
	    HIRES_ARCHES * ARCH_QUADS);
	_mesh_set(&_meshes[5], _pyramid_points, HIRES_PYRAMIDS * PYRAMID_POINTS, _pyramid_polygons,
	    _pyramid_attributes, HIRES_PYRAMIDS * PYRAMID_FACES);

#if POLYGON_BOXES
	_boxes_polygons_set();
#endif

	fix16_mat43_identity(&_world);

	// The camera doesn't move: every frame draws the same picture, which hires.py checks at a frame of its own
	// choosing; the work of the frame is still all done again each frame, which is the load measured.
	const camera_t camera = {
		.position = {
			.x = FIX16(HIRES_CAMERA_X),
			.y = FIX16(HIRES_CAMERA_Y),
			.z = FIX16(HIRES_CAMERA_Z)
		},
		.target = {
			.x = FIX16(HIRES_CAMERA_X),
			.y = FIX16(HIRES_CAMERA_Y),
			.z = FIX16(HIRES_CAMERA_Z - HIRES_TARGET_DISTANCE)
		},
		.up = {
			.x = FIX16(HIRES_UP_X),
			.y = FIX16(HIRES_UP_Y),
			.z = FIX16(HIRES_UP_Z)
		}
	};

	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, HIRES_RECORD_OFFSET);
	uint32_t frames = 0;
	// The window the screen's frame rate is counted over: its first frame and its first field.
	uint32_t window_frames = 0;
	uint32_t window_fields = _fields;

	for (uint32_t i = 0; i < HIRES_RECORD_WORDS; i++) {
		record[i] = 0;
	}
	record[HIRES_W_DONE] = HIRES_RECORD_DONE;

	while (true) {
		camera_lookat(&camera);
		camera_moveto(&camera);

#if POLYGON_BOXES
		for (uint32_t i = 0; i < BOX_POLYGONS; i++) {
			render_cmdt_insert(&_box_cmdts[i], FIX16(BOX_DEPTH));
		}
#endif
		for (uint32_t i = 0; i < MESHES; i++) {
			render_mesh_xform(&_meshes[i], &_world);
		}
		render_end();

		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();

		frames++;
		record[HIRES_W_FRAMES] = frames;

		const uint32_t polygons = render_cmdt_count_get();
		const uint32_t fields = _fields - window_fields;

		record[HIRES_W_POLYGONS] = polygons;

		if (fields >= HIRES_TEXT_FIELDS) {
			const uint32_t drawn = frames - window_frames;

			record[HIRES_W_WINDOW_FRAMES] = drawn;
			record[HIRES_W_WINDOW_FIELDS] = fields;
			window_frames = frames;
			window_fields += fields;

			dbgio_printf(AT(HIRES_TEXT_ROW, HIRES_TEXT_COL) "POLYGONS %4lu  FRAMES %3lu IN %3lu FIELDS",
			    (unsigned long)polygons, (unsigned long)drawn, (unsigned long)fields);
			dbgio_flush();
			// The text's DMA goes at the next V-blank-in, with the VDP2's registers as they are.
			vdp2_sync();
		}
	}
}

static void
_field_count(void *work __unused)
{
	_fields++;
}

static rgb1555_t
_colour(const uint8_t *rgb)
{
	return RGB1555(1, rgb[0], rgb[1], rgb[2]);
}

// A texture's dot: which of its set's four colours, by a pattern of its own, so every face shows edges and colours.
static uint8_t
_texel(uint32_t texture, uint32_t x, uint32_t y)
{
	switch (texture) {
	case HIRES_TEXTURE_FLOOR:
		// A stone tile: a grout line on its top and left edges, a checker of four light and dark squares, flecks.
		if ((x == 0) || (y == 0)) {
			return 3;
		}
		if ((((x * 7) + (y * 3)) % 11) == 0) {
			return 2;
		}
		return (uint8_t)(((x / 8) + (y / 8)) % 2);
	case HIRES_TEXTURE_WALL:
		// Bricks 8 dots high, the second row's offset by half a brick, with mortar between them.
		if (((y % 8) == 0) || ((x % 16) == ((y < 8) ? 0 : 8))) {
			return 3;
		}
		return (uint8_t)((((x + 8 * (y / 8)) / 16) + (y / 8) + ((x + y) / 5)) % 3);
	default:
		// The arches: stripes 4 dots wide, one of each colour.
		return (uint8_t)((x / 4) % HIRES_SET_COLOURS);
	}
}

// The characters into VDP1 VRAM: at 704 dots a byte a dot, its colour code (colour mode 4: the code is added to the
// bank, ST-013-R3 Figure 6.17, p. 90); at 352 a word a dot, its colour (colour mode 5).
static void
_textures_put(uint16_t bank)
{
	static const uint8_t firsts[HIRES_TEXTURES] = { HIRES_CODE_FLOOR, HIRES_CODE_WALL, HIRES_CODE_ARCH };

	(void)bank;

	for (uint32_t t = 0; t < HIRES_TEXTURES; t++) {
		volatile uint16_t * const dst = (volatile uint16_t *)VDP1_VRAM(TEXTURE_VRAM + (t * TEXTURE_STRIDE));

		for (uint32_t i = 0; i < TEXTURE_DOTS; i++) {
			const uint32_t x = i % HIRES_TEXTURE_SIZE;
			const uint32_t y = i / HIRES_TEXTURE_SIZE;
			const uint8_t code = (uint8_t)(firsts[t] + _texel(t, x, y));

#if HIGH
			// Two dots a word, the left one in the high byte (VDP1 VRAM is written a word at a time).
			if ((i & 1) == 0) {
				const uint8_t next = (uint8_t)(firsts[t] + _texel(t, x + 1, y));

				dst[i / 2] = (uint16_t)((code << 8) | next);
			}
#else
			dst[i] = _colour(_colours[code]).raw;
#endif
		}

		_textures[t].vram_index = TEXTURE_VRAM_INDEX(VDP1_VRAM(TEXTURE_VRAM + (t * TEXTURE_STRIDE)));
		_textures[t].size = TEXTURE_SIZE(HIRES_TEXTURE_SIZE, HIRES_TEXTURE_SIZE);
	}
}

// A textured face's attribute: a distorted sprite of the texture, its colour mode the frame buffer's.
static void
_attribute_set(attribute_t *attribute, uint32_t texture, uint16_t bank)
{
	attribute->control.raw = CTRL_DISTORTED_SPRITE;
#if HIGH
	attribute->draw_mode.raw = PMOD_TEXTURE_BANK;
	attribute->palette_data.raw = bank;
#else
	(void)bank;
	attribute->draw_mode.raw = PMOD_TEXTURE_RGB;
	attribute->palette_data.raw = 0;
#endif
	attribute->texture_slot = (texture_slot_t)texture;
	attribute->shading_slot = 0;
}

static void
_quad_set(polygon_t *polygon, uint16_t p0, uint16_t p1, uint16_t p2, uint16_t p3, bool textured)
{
	polygon->flags.sort_type = SORT_TYPE_CENTER;
	polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
	polygon->flags.use_texture = textured;
	polygon->indices.p0 = p0;
	polygon->indices.p1 = p1;
	polygon->indices.p2 = p2;
	polygon->indices.p3 = p3;
}

static fix16_vec3_t
_point(int32_t x, int32_t y, int32_t z)
{
	return (fix16_vec3_t){ .x = fix16_int32_from(x), .y = fix16_int32_from(y), .z = fix16_int32_from(z) };
}

// Half the floor: its rows from half * FLOOR_HALF_ROWS, a point a tile corner, a quad a tile.
static void
_floor_build(uint32_t half, uint16_t bank)
{
	const uint32_t columns = HIRES_FLOOR_COLUMNS + 1;

	for (uint32_t r = 0; r <= FLOOR_HALF_ROWS; r++) {
		const int32_t z = HIRES_FLOOR_NEAR - (int32_t)(((half * FLOOR_HALF_ROWS) + r) * HIRES_TILE);

		for (uint32_t c = 0; c < columns; c++) {
			_floor_points[half][(r * columns) + c] =
			    _point(-HIRES_HALF_WIDTH + (int32_t)(c * HIRES_TILE), 0, z);
		}
	}
	for (uint32_t r = 0; r < FLOOR_HALF_ROWS; r++) {
		for (uint32_t c = 0; c < HIRES_FLOOR_COLUMNS; c++) {
			const uint32_t q = (r * HIRES_FLOOR_COLUMNS) + c;
			const uint16_t near = (uint16_t)((r * columns) + c);
			const uint16_t far = (uint16_t)(near + columns);

			_quad_set(&_floor_polygons[half][q], far, (uint16_t)(far + 1), (uint16_t)(near + 1), near, true);
			_attribute_set(&_floor_attributes[half][q], HIRES_TEXTURE_FLOOR, bank);
		}
	}
}

// A wall: side 0 at -HIRES_HALF_WIDTH, side 1 at +HIRES_HALF_WIDTH, a point a corner of its tiles.
static void
_wall_build(uint32_t side, uint16_t bank)
{
	const int32_t x = (side == 0) ? -HIRES_HALF_WIDTH : HIRES_HALF_WIDTH;
	const uint32_t heights = HIRES_WALL_ROWS + 1;

	for (uint32_t r = 0; r <= HIRES_FLOOR_ROWS; r++) {
		const int32_t z = HIRES_FLOOR_NEAR - (int32_t)(r * HIRES_TILE);

		for (uint32_t h = 0; h < heights; h++) {
			_wall_points[side][(r * heights) + h] = _point(x, (int32_t)(h * HIRES_TILE), z);
		}
	}
	for (uint32_t r = 0; r < HIRES_FLOOR_ROWS; r++) {
		for (uint32_t h = 0; h < HIRES_WALL_ROWS; h++) {
			const uint32_t q = (r * HIRES_WALL_ROWS) + h;
			const uint16_t near = (uint16_t)((r * heights) + h);
			const uint16_t far = (uint16_t)(near + heights);

			// The character's top on the upper edge.
			_quad_set(&_wall_polygons[side][q], (uint16_t)(near + 1), (uint16_t)(far + 1), far, near, true);
			_attribute_set(&_wall_attributes[side][q], HIRES_TEXTURE_WALL, bank);
		}
	}
}

// The arches: each a ring of HIRES_ARCH_SEGMENTS + 1 points on its outer edge, its inner edge and the inner edge of
// its back, from the right wall over to the left; a face a segment in front and one under it.
static void
_arches_build(uint16_t bank)
{
	for (uint32_t a = 0; a < HIRES_ARCHES; a++) {
		const int32_t z = HIRES_ARCH_FIRST - (int32_t)(a * HIRES_ARCH_GAP);
		const uint32_t first = a * ARCH_POINTS;

		for (uint32_t s = 0; s <= HIRES_ARCH_SEGMENTS; s++) {
			const angle_t angle = (angle_t)((HALF_TURN * (int32_t)s) / HIRES_ARCH_SEGMENTS);
			fix16_t sine;
			fix16_t cosine;

			fix16_sincos(angle, &sine, &cosine);

			fix16_vec3_t * const outer = &_arch_points[first + s];
			fix16_vec3_t * const inner = &_arch_points[first + (HIRES_ARCH_SEGMENTS + 1) + s];
			fix16_vec3_t * const back = &_arch_points[first + (2 * (HIRES_ARCH_SEGMENTS + 1)) + s];

			outer->x = fix16_mul(cosine, FIX16(HIRES_HALF_WIDTH));
			outer->y = FIX16(HIRES_ARCH_SPRING) + fix16_mul(sine, FIX16(HIRES_HALF_WIDTH));
			outer->z = fix16_int32_from(z);
			inner->x = fix16_mul(cosine, FIX16(HIRES_ARCH_INNER));
			inner->y = FIX16(HIRES_ARCH_SPRING) + fix16_mul(sine, FIX16(HIRES_ARCH_INNER));
			inner->z = outer->z;
			*back = *inner;
			back->z = fix16_int32_from(z - HIRES_ARCH_DEPTH);
		}
		for (uint32_t s = 0; s < HIRES_ARCH_SEGMENTS; s++) {
			const uint16_t o = (uint16_t)(first + s);
			const uint16_t i = (uint16_t)(o + HIRES_ARCH_SEGMENTS + 1);
			const uint16_t b = (uint16_t)(i + HIRES_ARCH_SEGMENTS + 1);
			const uint32_t q = (a * ARCH_QUADS) + (2 * s);

			_quad_set(&_arch_polygons[q], o, (uint16_t)(o + 1), (uint16_t)(i + 1), i, true);
			_attribute_set(&_arch_attributes[q], HIRES_TEXTURE_ARCH, bank);
			_quad_set(&_arch_polygons[q + 1], i, (uint16_t)(i + 1), (uint16_t)(b + 1), b, true);
			_attribute_set(&_arch_attributes[q + 1], HIRES_TEXTURE_ARCH, bank);
		}
	}
}

// The pyramids: four corners and an apex; each face a polygon of one colour, a triangle as a quad whose last two
// vertices are the apex.
static void
_pyramids_build(uint16_t bank)
{
	const int32_t half = HIRES_PYRAMID_BASE / 2;

	for (uint32_t p = 0; p < HIRES_PYRAMIDS; p++) {
		const int32_t x = ((p % 2) == 0) ? -HIRES_PYRAMID_X : HIRES_PYRAMID_X;
		const int32_t z = HIRES_PYRAMID_FIRST - (int32_t)((p / 2) * HIRES_PYRAMID_GAP);
		const uint32_t first = p * PYRAMID_POINTS;

		_pyramid_points[first + 0] = _point(x - half, 0, z + half);
		_pyramid_points[first + 1] = _point(x + half, 0, z + half);
		_pyramid_points[first + 2] = _point(x + half, 0, z - half);
		_pyramid_points[first + 3] = _point(x - half, 0, z - half);
		_pyramid_points[first + 4] = _point(x, HIRES_PYRAMID_HEIGHT, z);

		for (uint32_t f = 0; f < PYRAMID_FACES; f++) {
			const uint32_t q = (p * PYRAMID_FACES) + f;
			const uint16_t apex = (uint16_t)(first + 4);
			const uint8_t code = (uint8_t)(HIRES_CODE_PYRAMID + f);
			attribute_t * const attribute = &_pyramid_attributes[q];

			_quad_set(&_pyramid_polygons[q], (uint16_t)(first + f), (uint16_t)(first + ((f + 1) % 4)), apex,
			    apex, false);
			attribute->control.raw = CTRL_POLYGON;
			attribute->draw_mode.raw = PMOD_POLYGON;
#if HIGH
			// the upper 8 bits are ignored for non-textured colors with 8 bits a dot (p. 157): the code itself.
			attribute->palette_data.raw = (uint16_t)(bank | code);
#else
			(void)bank;
			attribute->palette_data.raw = _colour(_colours[code]).raw;
#endif
			attribute->texture_slot = 0;
			attribute->shading_slot = 0;
		}
	}
}

static void
_mesh_set(mesh_t *mesh, const fix16_vec3_t *points, uint32_t point_count, const polygon_t *polygons,
    const attribute_t *attributes, uint32_t polygon_count)
{
	mesh->points = points;
	mesh->points_count = point_count;
	mesh->normals = _normals;
	mesh->polygons = polygons;
	mesh->attributes = attributes;
	mesh->polygons_count = polygon_count;
}

#if PLANE_BOXES
// NBG0: the boxes as cells of one colour over a transparent page, over the sprite, blended with what is under them
// by the VDP2's colour calculation at HIRES_CC_RATIO, or (the opaque control) with the enable bit left off.
static void
_boxes_plane_set(void)
{
	// Tile k is all dot k (4 bits a dot, 16 colours, ST-058-R2 Table 4.1, p. 53).
	for (uint32_t k = 0; k < PLANE_TILES; k++) {
		uint32_t word = 0;

		for (uint32_t n = 0; n < TILE_NIBBLES; n++) {
			word = (word << 4) | k;
		}
		for (uint32_t i = 0; i < TILE_WORDS; i++) {
			_tiles[(k * TILE_WORDS) + i] = word;
		}
	}

	for (uint32_t k = 0; k < HIRES_BOXES; k++) {
		const uint8_t rgb[3] = { (uint8_t)_boxes[k][4], (uint8_t)_boxes[k][5], (uint8_t)_boxes[k][6] };

		_box_palette[(k == 0) ? DOT_BOX_0 : (DOT_BOX_OTHERS + k - 1)] = _colour(rgb).raw;
	}
	_box_palette[DOT_STRIPE] = _colour(_stripe).raw;

	for (uint32_t i = 0; i < MAP_CELLS; i++) {
		_map[i] = PLANE_CELL(0, 0, 0);
	}
	for (uint32_t k = 0; k < HIRES_BOXES; k++) {
		const uint32_t left = (uint32_t)_boxes[k][0] / PLANE_CELL_DOTS;
		const uint32_t top = (uint32_t)_boxes[k][1] / PLANE_CELL_DOTS;
		const uint32_t width = (uint32_t)_boxes[k][2] / PLANE_CELL_DOTS;
		const uint32_t height = (uint32_t)_boxes[k][3] / PLANE_CELL_DOTS;

		for (uint32_t y = top; y < (top + height); y++) {
			for (uint32_t x = left; x < (left + width); x++) {
				uint32_t tile;

				if (k == 0) {
					tile = (((x - left) % 2) == 0) ? DOT_BOX_0 : DOT_STRIPE;
				} else {
					tile = DOT_BOX_OTHERS + k - 1;
				}
				_map[(y * PLANE_PAGE_CELLS) + x] = PLANE_CELL(tile, 0, 0);
			}
		}
	}

	static plane_t plane;

	plane = (plane_t){
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tiles,
		.tile_count = PLANE_TILES,
		.map = _map,
		.map_width = PLANE_PAGE_CELLS,
		.map_height = PLANE_PAGE_CELLS,
		.palettes = _box_palette,
		.palette_count = 1,
		.priority = HIRES_BOX_PRIORITY,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};

	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	config.cram_first = PLANE_CRAM;
	// One block: dbgio's colours are the last of the colour RAM (dbgio.h), which a claim to its end would take.
	config.cram_count = PLANE_CRAM_BLOCK;
	// The record's bytes at the end of VRAM-B0 (hires.h).
	config.reserved[HIRES_RECORD_BANK] = HIRES_RECORD_RESERVE;

	static plane_layer_t layer;

	plane_layer_set(&layer, &plane, 1, &config);

	// The ratio and the mode are set on both discs; only the enable bit tells them apart.
	vdp2_scrn_cc_ratio_set(VDP2_SCRN_NBG0, HIRES_CC_RATIO);
	vdp2_scrn_cc_mode_set(VDP2_SCRN_CC_RATIO_TOP);
#if HIRES_CASE == HIRES_CASE_TRANSLUCENT
	vdp2_scrn_cc_set(VDP2_SCRN_NBG0);
#endif
}
#endif

#if POLYGON_BOXES
// The boxes at 352 dots, half of every x, as VDP1 polygons of RGB colours drawn with half-transparency over the
// frame buffer's RGB dots (ST-013-R3 p. 93: the original graphic and the background must be RGB codes). Their
// vertices are libmic3d's local coordinates, from the screen's centre (render.c's local coordinate command).
static void
_boxes_polygon_put(vdp1_cmdt_t *cmdt, int32_t left, int32_t top, int32_t width, int32_t height, rgb1555_t colour)
{
	const int16_t x0 = (int16_t)((left / HIRES_LOW_SCALE) - (HIRES_LOW_WIDTH / 2));
	const int16_t x1 = (int16_t)(x0 + (width / HIRES_LOW_SCALE) - 1);
	const int16_t y0 = (int16_t)(top - (HIRES_HEIGHT / 2));
	const int16_t y1 = (int16_t)(y0 + height - 1);

	*cmdt = (vdp1_cmdt_t){ 0 };
	cmdt->cmd_ctrl = CTRL_POLYGON_ALONE;
	cmdt->cmd_pmod = PMOD_POLYGON_HALF_TRANSPARENT;
	cmdt->cmd_colr = colour.raw;
	cmdt->cmd_xa = x0;
	cmdt->cmd_ya = y0;
	cmdt->cmd_xb = x1;
	cmdt->cmd_yb = y0;
	cmdt->cmd_xc = x1;
	cmdt->cmd_yc = y1;
	cmdt->cmd_xd = x0;
	cmdt->cmd_yd = y1;
}

static void
_boxes_polygons_set(void)
{
	assert((_boxes[0][2] == (HIRES_BOX_0_STRIPES * HIRES_STRIPE)) && "hires.h: box 0's stripes don't fill it");

	const uint8_t box_0[3] = { (uint8_t)_boxes[0][4], (uint8_t)_boxes[0][5], (uint8_t)_boxes[0][6] };

	for (uint32_t s = 0; s < HIRES_BOX_0_STRIPES; s++) {
		_boxes_polygon_put(&_box_cmdts[s], _boxes[0][0] + (int32_t)(s * HIRES_STRIPE), _boxes[0][1], HIRES_STRIPE,
		    _boxes[0][3], _colour(((s % 2) == 0) ? box_0 : _stripe));
	}
	for (uint32_t k = 1; k < HIRES_BOXES; k++) {
		const uint8_t rgb[3] = { (uint8_t)_boxes[k][4], (uint8_t)_boxes[k][5], (uint8_t)_boxes[k][6] };

		_boxes_polygon_put(&_box_cmdts[HIRES_BOX_0_STRIPES + k - 1], _boxes[k][0], _boxes[k][1], _boxes[k][2],
		    _boxes[k][3], _colour(rgb));
	}
}
#endif
