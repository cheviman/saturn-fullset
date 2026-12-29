/**
 *    Name:         main.c
 *    Description:  Sprites that stand in the scene (#1176): SPRITES of them over a ground of MESHES small meshes, at
 *                  PLACES camera places, drawn five ways: a mesh with a face the size of each sprite, which is the
 *                  reference; render_sprites_xform; the list of meshes with an instance of sprites, posted to the
 *                  slave; and, for what #1176 measured, the points by render_points_xform with a table for each by
 *                  render_cmdts_take or all of them by render_cmdts_depths_take. The camera isn't turned, so a face's
 *                  corner is in view space the sum that a sprite's side is, and both must come out at the same dot.
 *                  After each frame the list in VDP1 VRAM is hashed as the VDP1 takes it, twice: each command's
 *                  box, character, size and colour, which a face and a sprite have the same, and every word of it.
 *                  It also compares render_points_xform with render_point_xform point by point, with both cameras,
 *                  and says where the sides of a sprite larger than the VDP1's coordinates go. The report goes by the
 *                  SCI, for mic3d_sprites.py, and to the screen.
 *                  SPRITES_WRONG is a control: 1 has a side of one sprite a unit further, 2 posts a sprite less.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <mic3d.h>
#include <cpu/perf.h>

#ifndef SPRITES_WRONG
#define SPRITES_WRONG		0
#endif

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SPRITE_PRIORITY		4

#define FOV_ANGLE		DEG2ANGLE(90.0f)
#define ORTHO_SCALE		FIX16(4.0f)
#define NEAR_LEVEL		5
#define FAR_LEVEL		2
#define SORT_LISTS		256

#define TEXTURE_SIDE		16
#define TEXTURES		2

// The sprites (#1176 measured 77 in a picture) in columns, each row further and higher, some behind the camera
#define SPRITES			77
#define COLUMNS			11
#define COLUMN_STEP		6
#define ROW_STEP		14
#define NEAREST			4
// A sprite's half, less half a dot of its picture's 16: a unit and a half across, and two up and down
#define HALF_ACROSS		FIX16(1.40625f)
#define HALF_DOWN		FIX16(1.875f)
// The control's unit
#define WRONG_UNIT		FIX16(1.0f)
#define WRONG_SPRITE		40

// The ground: patches of 4 faces
#define ACROSS			5
#define DEEP			8
#define MESHES			(ACROSS * DEEP)
#define MESH_SIDE		12
#define GROUND_POINTS		9
#define GROUND_FACES		4

#define PLACES			8
// Equal frames drawn: the last is timed
#define SETTLE			2

// How far from the middle a point's table may be: past the screen's sides, and inside the VDP1's coordinates
#define TABLE_REACH		500

// A sprite whose sides are past -1024 to 1023 both ways, right before the camera
#define HUGE_HALF		FIX16(200.0f)
#define HUGE_DEPTH		FIX16(-12.0f)

enum {
	WAY_FACES,
	WAY_SPRITES,
	WAY_POSTED,
	WAY_TAKE_EACH,
	WAY_TAKE_DEPTHS,
	WAYS
};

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

static sort_list_t _sort_lists[SORT_LISTS];
static texture_t _textures[TEXTURES];

// The sprites, their pictures and the mesh with a face for each
static render_sprite_t _sprites[SPRITES];
static vdp1_cmdt_t _pictures[TEXTURES];
static fix16_vec3_t _face_points[4 * SPRITES];
static polygon_t _face_polygons[SPRITES];
static attribute_t _face_attributes[SPRITES];
static mesh_t _faces;
static fix16_mat43_t _still;

static fix16_vec3_t _ground_points[GROUND_POINTS];
static polygon_t _ground_polygons[GROUND_FACES];
static attribute_t _ground_attributes[GROUND_FACES];
static mesh_t _ground;
static fix16_mat43_t _ground_worlds[MESHES];

// The sprites first, over what is given after them at the same depth
static render_mesh_instance_t _instances[1 + MESHES];

// render_points_xform's and what is done with them
static fix16_vec3_t _points[SPRITES];
static xform_t _xforms[SPRITES];
static fix16_t _depths[SPRITES];
static vdp1_cmdt_t *_taken[SPRITES];

// The camera's place, in units
static const int8_t _places[PLACES][3] = {
	{ 0, 0, 0 }, { 5, 1, 3 }, { -5, 2, 9 }, { 9, -2, 12 }, { -11, 0, 20 }, { 2, 6, 27 }, { 17, -3, 1 }, { -17, 3, 5 }
};

static cpu_perf_t _times[WAYS];
static uint32_t _commands[WAYS];
static uint32_t _boxes[WAYS];
static uint32_t _drawn[WAYS];

static void
_texture_make(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	volatile uint16_t *texel = (volatile uint16_t *)partitions.texture_base;

	for (uint32_t t = 0; t < TEXTURES; t++) {
		_textures[t].vram_index = TEXTURE_VRAM_INDEX(texel);
		_textures[t].size = TEXTURE_SIZE(TEXTURE_SIDE, TEXTURE_SIDE);

		for (uint32_t i = 0; i < (TEXTURE_SIDE * TEXTURE_SIDE); i++) {
			const bool light = (((i / 4) ^ (i / (4 * TEXTURE_SIDE))) & 1) != 0;

			*texel++ = (light ? RGB1555(1, 28, 28 - (20 * t), 6) : RGB1555(1, 10, 6, 6 + (20 * t))).raw;
		}

		// The words a face of the mesh leaves: 32,768 colours, in CMDPMOD's bits 5 to 3 (ST-013-R3, 6.4)
		_pictures[t].cmd_draw_mode.color_mode = VDP1_CMDT_CM_RGB_32768;
		_pictures[t].cmd_srca = _textures[t].vram_index;
		_pictures[t].cmd_size = _textures[t].size;
	}

	tlist_set(_textures, TEXTURES);
}

// Four points of a face at a sprite's sides: in view space x grows to the screen's left and y down it
static void
_face_place(uint32_t s)
{
	const render_sprite_t * const sprite = &_sprites[s];
	fix16_vec3_t * const points = &_face_points[4 * s];

	for (uint32_t k = 0; k < 4; k++) {
		points[k].x = sprite->point.x - (((k == 1) || (k == 2)) ? sprite->right : sprite->left);
		points[k].y = sprite->point.y + ((k >= 2) ? sprite->bottom : sprite->top);
		points[k].z = sprite->point.z;
	}
}

static void
_sprites_make(void)
{
	for (uint32_t s = 0; s < SPRITES; s++) {
		render_sprite_t * const sprite = &_sprites[s];
		const int32_t row = (int32_t)(s / COLUMNS);

		sprite->point.x = fix16_int32_from(((int32_t)(s % COLUMNS) - (COLUMNS / 2)) * COLUMN_STEP) + (fix16_t)(s * 977);
		sprite->point.y = fix16_int32_from(3 - (2 * row)) + (fix16_t)(s * 1571);
		sprite->point.z = fix16_int32_from(-NEAREST - (row * ROW_STEP)) + (fix16_t)(s * 2203);
		sprite->left = -HALF_ACROSS;
		sprite->top = -HALF_DOWN;
		sprite->right = HALF_ACROSS;
		sprite->bottom = HALF_DOWN;
		sprite->cmdt = &_pictures[s % TEXTURES];

		_points[s] = sprite->point;
		_face_place(s);

		polygon_t * const polygon = &_face_polygons[s];

		polygon->indices.p0 = (uint16_t)(4 * s);
		polygon->indices.p1 = (uint16_t)((4 * s) + 1);
		polygon->indices.p2 = (uint16_t)((4 * s) + 2);
		polygon->indices.p3 = (uint16_t)((4 * s) + 3);
		polygon->flags.sort_type = SORT_TYPE_CENTER;
		polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
		polygon->flags.use_texture = true;

		_face_attributes[s].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		_face_attributes[s].control.command = COMMAND_TYPE_DISTORTED_SPRITE;
		_face_attributes[s].draw_mode.color_mode = VDP1_CMDT_CM_RGB_32768;
		_face_attributes[s].texture_slot = (texture_slot_t)(s % TEXTURES);
	}

	_faces.points = _face_points;
	_faces.points_count = 4 * SPRITES;
	_faces.polygons = _face_polygons;
	_faces.attributes = _face_attributes;
	_faces.polygons_count = SPRITES;
	_faces.bound.radius = MESH_BOUND_NONE;

	if (SPRITES_WRONG == 1) {
		_sprites[WRONG_SPRITE].right += WRONG_UNIT;
	}
}

static void
_ground_make(void)
{
	for (uint32_t p = 0; p < GROUND_POINTS; p++) {
		_ground_points[p].x = fix16_int32_from((int32_t)(p % 3) * (MESH_SIDE / 2));
		_ground_points[p].y = fix16_int32_from(6);
		_ground_points[p].z = fix16_int32_from(-(int32_t)(p / 3) * (MESH_SIDE / 2));
	}

	for (uint32_t f = 0; f < GROUND_FACES; f++) {
		const uint32_t corner = ((f / 2) * 3) + (f % 2);
		polygon_t * const polygon = &_ground_polygons[f];

		polygon->indices.p0 = (uint16_t)corner;
		polygon->indices.p1 = (uint16_t)(corner + 1);
		polygon->indices.p2 = (uint16_t)(corner + 4);
		polygon->indices.p3 = (uint16_t)(corner + 3);
		polygon->flags.sort_type = SORT_TYPE_CENTER;
		polygon->flags.plane_type = PLANE_TYPE_DOUBLE;

		_ground_attributes[f].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		_ground_attributes[f].control.command = COMMAND_TYPE_POLYGON;
		_ground_attributes[f].palette_data.base_color = RGB1555(1, 4, 12 + (4 * f), 4);
	}

	_ground.points = _ground_points;
	_ground.points_count = GROUND_POINTS;
	_ground.polygons = _ground_polygons;
	_ground.attributes = _ground_attributes;
	_ground.polygons_count = GROUND_FACES;
	_ground.bound.radius = MESH_BOUND_NONE;

	_instances[0] = (render_mesh_instance_t){ .sprites = _sprites,
		.sprites_count = SPRITES - ((SPRITES_WRONG == 2) ? 1 : 0), .world_matrix = &_still };

	for (uint32_t m = 0; m < MESHES; m++) {
		fix16_mat43_identity(&_ground_worlds[m]);
		_ground_worlds[m].translation.x = fix16_int32_from(((int32_t)(m % ACROSS) * MESH_SIDE) - (ACROSS * MESH_SIDE / 2));
		_ground_worlds[m].translation.z = fix16_int32_from(-(int32_t)(m / ACROSS) * MESH_SIDE);

		_instances[1 + m] = (render_mesh_instance_t){ .mesh = &_ground, .world_matrix = &_ground_worlds[m] };
	}
}

// The camera looks to -z and isn't turned: view space is the world's, moved
static void
_camera_place(uint32_t place)
{
	fix16_mat43_t * const camera = camera_matrix_get();

	fix16_mat43_identity(camera);
	camera->translation.x = fix16_int32_from(_places[place][0]);
	camera->translation.y = fix16_int32_from(_places[place][1]);
	camera->translation.z = fix16_int32_from(_places[place][2]);
}

static uint32_t
_hash_word(uint32_t hash, uint32_t word)
{
	return (hash ^ word) * 0x01000193UL;
}

// FNV-1a over the list as the VDP1 takes it: of a command with a character its box, its character, size and colour in
// _boxes, whichever corner it starts from, and every word but the link in _drawn
static void
_list_hash(uint32_t way)
{
	const volatile uint16_t * const vram = (const volatile uint16_t *)VDP1_VRAM(0);
	uint32_t boxes = _boxes[way];
	uint32_t drawn = _drawn[way];
	uint32_t at = 0;
	uint32_t back = 0;

	for (uint32_t n = 0; n < 4096; n++) {
		const volatile uint16_t * const cmdt = &vram[at / 2];
		const uint16_t ctrl = cmdt[0];

		if ((ctrl & 0x8000) != 0) {
			break;
		}

		const uint32_t command = ctrl & 15;

		if ((ctrl & 0x4000) == 0) {
			int32_t left = INT16_MAX, right = INT16_MIN, top = INT16_MAX, bottom = INT16_MIN;

			drawn = _hash_word(drawn, ((uint32_t)(ctrl & 0x8FFF) << 16) | cmdt[2]);
			drawn = _hash_word(drawn, ((uint32_t)cmdt[3] << 16) | cmdt[4]);
			drawn = _hash_word(drawn, cmdt[5]);

			for (uint32_t k = 0; k < 4; k++) {
				// A scaled sprite's B and D aren't read (ST-013-R3, 7.2)
				if ((command == VDP1_CMDT_SCALED_SPRITE) && ((k & 1) != 0)) {
					continue;
				}

				const int32_t x = (int16_t)cmdt[6 + (2 * k)];
				const int32_t y = (int16_t)cmdt[7 + (2 * k)];

				left = (x < left) ? x : left;
				right = (x > right) ? x : right;
				top = (y < top) ? y : top;
				bottom = (y > bottom) ? y : bottom;
				drawn = _hash_word(drawn, ((uint32_t)x << 16) | (uint16_t)y);
			}

			boxes = _hash_word(boxes, ((uint32_t)left << 16) | (uint16_t)top);
			boxes = _hash_word(boxes, ((uint32_t)right << 16) | (uint16_t)bottom);

			if (command < VDP1_CMDT_POLYGON) {
				boxes = _hash_word(boxes, ((uint32_t)cmdt[4] << 16) | cmdt[5]);
			} else {
				boxes = _hash_word(boxes, cmdt[3]);
			}
		}

		// CMDCTRL's JP: where the next command is (ST-013-R3, 6.2)
		const uint32_t jump = (ctrl >> 12) & 3;
		const uint32_t after = at + 32;
		const uint32_t link = (uint32_t)cmdt[1] * 8;

		at = (jump == 0) ? after : ((jump == 3) ? back : link);

		if (jump == 2) {
			back = after;
		}
	}

	_boxes[way] = boxes;
	_drawn[way] = drawn;
}

static int16_t
_reach_hold(int16_t coord)
{
	return (coord < -TABLE_REACH) ? -TABLE_REACH : ((coord > TABLE_REACH) ? TABLE_REACH : coord);
}

// A table for each point, all of them the same size: what a program without render_sprites_xform does
static void
_points_draw(bool each)
{
	render_points_xform(&_still, _points, _xforms, SPRITES);

	const fix16_t eye = camera_matrix_get()->translation.z;

	for (uint32_t s = 0; s < SPRITES; s++) {
		_depths[s] = _points[s].z + eye;
	}

	if (each) {
		for (uint32_t s = 0; s < SPRITES; s++) {
			_taken[s] = render_cmdts_take(1, _depths[s]);
		}
	} else {
		(void)render_cmdts_depths_take(_depths, SPRITES, _taken);
	}

	for (uint32_t s = 0; s < SPRITES; s++) {
		vdp1_cmdt_t * const cmdt = _taken[s];

		if (cmdt == NULL) {
			continue;
		}

		const int16_t x = _reach_hold(_xforms[s].screen_point.x);
		const int16_t y = _reach_hold(_xforms[s].screen_point.y);

		*cmdt = _pictures[s % TEXTURES];
		cmdt->cmd_ctrl = VDP1_CMDT_SCALED_SPRITE;
		cmdt->cmd_xa = x - (TEXTURE_SIDE / 2);
		cmdt->cmd_ya = y - (TEXTURE_SIDE / 2);
		cmdt->cmd_xc = x + (TEXTURE_SIDE / 2) - 1;
		cmdt->cmd_yc = y + (TEXTURE_SIDE / 2) - 1;
	}
}

static void
_ground_draw(void)
{
	for (uint32_t m = 0; m < MESHES; m++) {
		render_mesh_xform(&_ground, &_ground_worlds[m]);
	}
}

static void
_frame_draw(uint32_t way, bool timed)
{
	cpu_perf_t unused;
	cpu_perf_t * const time = timed ? &_times[way] : &unused;

	cpu_perf_clear(&unused);
	render_cpus_set((way == WAY_POSTED) ? RENDER_CPUS_SPLIT : RENDER_CPUS_MASTER);

	// The posted way's time is the post's, the rest the sprites' alone
	cpu_perf_start(time);

	switch (way) {
	case WAY_FACES:
		render_mesh_xform(&_faces, &_still);
		break;
	case WAY_SPRITES:
		render_sprites_xform(_sprites, SPRITES, &_still);
		break;
	case WAY_POSTED:
		render_meshes_post(_instances, 1 + MESHES);
		break;
	default:
		_points_draw(way == WAY_TAKE_EACH);
		break;
	}

	cpu_perf_stop(time);

	if (way == WAY_POSTED) {
		render_meshes_wait();
	} else {
		_ground_draw();
	}

	render_end();

	if (timed) {
		_commands[way] += render_cmdt_count_get();
	}

	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
	vdp2_sync_wait();
	vdp1_sync_wait();
}

// How many of the points render_points_xform gives apart from render_point_xform, and the time of each way
static uint32_t
_points_compare(cpu_perf_t *all, cpu_perf_t *each)
{
	uint32_t apart = 0;

	cpu_perf_start(all);
	render_points_xform(&_still, _points, _xforms, SPRITES);
	cpu_perf_stop(all);

	for (uint32_t s = 0; s < SPRITES; s++) {
		xform_t xform;

		cpu_perf_start(each);
		render_point_xform(&_still, &_points[s], &xform);
		cpu_perf_stop(each);

		apart += (xform.screen_point.x != _xforms[s].screen_point.x) ||
		    (xform.screen_point.y != _xforms[s].screen_point.y) || (xform.depth_value != _xforms[s].depth_value);
	}

	return apart;
}

// The sides of a sprite past the VDP1's coordinates, from the only command the frame has after the first ones
static void
_huge_report(void)
{
	static render_sprite_t huge;

	huge = (render_sprite_t){ .left = -HUGE_HALF, .top = -HUGE_HALF, .right = HUGE_HALF, .bottom = HUGE_HALF,
		.point = { .z = HUGE_DEPTH }, .cmdt = &_pictures[0] };

	_camera_place(0);
	render_sprites_xform(&huge, 1, &_still);

	// The next table of the pool is the one after the sprite's
	vdp1_cmdt_t * const next = render_cmdts_take(1, HUGE_DEPTH);
	const vdp1_cmdt_t cmdt = next[-1];

	*next = cmdt;
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	printf("huge %d %d %d %d\n", cmdt.cmd_xa, cmdt.cmd_ya, cmdt.cmd_xc, cmdt.cmd_yc);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	static const char * const names[WAYS] = { "faces", "sprites", "posted", "take each", "take all" };

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	cpu_jobs_init();
	cpu_perf_init();

	mic3d_init(&_workarea);
	render_perspective_set(FOV_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	fix16_mat43_identity(&_still);

	_texture_make();
	_sprites_make();
	_ground_make();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();

	for (uint32_t way = 0; way < WAYS; way++) {
		cpu_perf_clear(&_times[way]);
	}

	cpu_perf_t all, each;
	uint32_t apart = 0;

	cpu_perf_clear(&all);
	cpu_perf_clear(&each);

	// The ways of a place in an order turned by the place, and the other way around in the second half
	for (uint32_t p = 0; p < PLACES; p++) {
		_camera_place(p);

		for (uint32_t o = 0; o < WAYS; o++) {
			const uint32_t turn = (p + o) % WAYS;
			const uint32_t way = (p < (PLACES / 2)) ? turn : (WAYS - 1 - turn);

			for (uint32_t i = 0; i < SETTLE; i++) {
				_frame_draw(way, i == (SETTLE - 1));
			}

			_list_hash(way);
		}

		apart += _points_compare(&all, &each);
	}

	for (uint32_t way = 0; way < WAYS; way++) {
		printf("way %lu us %lu commands %lu boxes %08lX drawn %08lX\n", (unsigned long)way,
			(unsigned long)(cpu_perf_us_get(&_times[way]) / PLACES), (unsigned long)(_commands[way] / PLACES),
			(unsigned long)_boxes[way], (unsigned long)_drawn[way]);
	}

	printf("points apart %lu all %lu each %lu\n", (unsigned long)apart,
		(unsigned long)(cpu_perf_us_get(&all) / PLACES), (unsigned long)(cpu_perf_us_get(&each) / PLACES));

	_huge_report();

	// The orthographic camera's points, which render_points_xform does as before
	cpu_perf_t unused;

	cpu_perf_clear(&unused);
	render_orthographic_set(ORTHO_SCALE);
	printf("ortho apart %lu\n", (unsigned long)_points_compare(&unused, &unused));

	dbgio_printf("\x1B[H\x1B[2J#1176, %u sprites, us a frame\n\n", SPRITES);

	for (uint32_t way = 0; way < WAYS; way++) {
		dbgio_printf("%-10s %5lu %08lX\n", names[way], (unsigned long)(cpu_perf_us_get(&_times[way]) / PLACES),
			(unsigned long)_boxes[way]);
	}

	dbgio_printf("\npoints: %lu together, %lu one by one\n", (unsigned long)(cpu_perf_us_get(&all) / PLACES),
		(unsigned long)(cpu_perf_us_get(&each) / PLACES));
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("done\n");

	while (true) {
	}
}
