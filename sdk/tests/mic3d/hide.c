/**
 *    Name:         hide.c
 *    Description:  The test disc of libmic3d's occluders and portals (#702): hide.h's steps, each drawn without their
 *                  tests (RENDER_CULL_FRUSTUM) and with them (RENDER_CULL_ALL), whose pictures, read from the VDP1's
 *                  frame buffer before it is shown, must be the same dot for dot, and with them no dot is outside the
 *                  portals' rectangles (#1016). hide.py runs it and checks the record it leaves in VDP2 VRAM; the page
 *                  shows the same for a console.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: the dots outside the portals' rectangles, #1016)
 *    Author:       Sebastian Toyos
 */

#include <stdlib.h>

#include <janus.h>
#include <mic3d.h>
#include "hide.h"
#include "random.h"

#ifdef MIC3D_HIDE_CONTROL
#define HIDE_TITLE "mic3d_hide 0.2.0 (#702) CONTROL"
#else
#define HIDE_TITLE "mic3d_hide 0.2.0 (#702)"
#endif

#define KIND_FACING 0
#define KIND_SLANTED 1
#define KIND_PORTAL 2
#define KIND_NESTED 3

#define CORNERS 4

// The back screen's colour word, the last word of bank B1 (main.c's BACK_VRAM).
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1FFFE)

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + HIDE_RECORD_OFFSET))

// main.c's: above the back screen, the only other layer until the page.
#define SPRITE_PRIORITY 6
#define SPRITE_HIDDEN 0

// An untextured polygon that calls the next command, transparent codes and end codes off, replaced (cull.c's). A frame
// buffer of 16 bits a dot takes the colour word whole: a mesh's face's is its own, an occluder's past them all.
#define FACE_CTRL 0x1004
#define FACE_PMOD 0x00C0
#define FACE_COLOR 0x0100
#define OCCLUDER_COLOR 0x4000

// The frame buffer the VDP1 draws in, at 16 bits a dot: 512 dots a row (ST-013-R3 2.2, p. 16).
#define FRAME_BUFFER 0x25C80000UL
#define FRAME_BUFFER_PITCH 1024
#define WIDTH 352
#define HEIGHT 224

// The far plane: level 1 of a view distance of 176 units, at 90 degrees. The field of view is that one.
#define FAR_LEVEL 1
#define NEAR_LEVEL 5
#define VIEW_UNITS 176
#define FAR_UNITS (VIEW_UNITS << FAR_LEVEL)

#ifdef MIC3D_HIDE_CONTROL
#define CULLS_ON (RENDER_CULL_ALL & ~RENDER_CULL_PORTAL_FACES)
#else
#define CULLS_ON RENDER_CULL_ALL
#endif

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

static sort_list_t _sort_lists[HIDE_SORT_LISTS];

static fix16_vec3_t _points[HIDE_MESHES][HIDE_POINTS];
static polygon_t _polygons[HIDE_FACES];
static attribute_t _attributes[HIDE_MESHES][HIDE_FACES];
static mesh_t _meshes[HIDE_MESHES];
static fix16_mat43_t _worlds[HIDE_MESHES];

// What a step puts before the meshes: at most two quads, by their corners in view space and in the world, and the depth
// each is painted at.
typedef struct {
	fix16_vec3_t view[CORNERS];
	fix16_vec3_t world[CORNERS];
	// What libmic3d is given: the same corners, but the control's.
	fix16_vec3_t given[CORNERS];
	int16_vec2_t screen[CORNERS];
	fix16_vec3_t middle;
	fix16_vec3_t normal;
	fix16_t paint_z;
} quad_t;

static quad_t _quads[2];
static uint32_t _quads_count;

// The camera's rotation, which is all the camera has, turned back.
static fix16_mat33_t _back;
static bool _orthographic;
static fix16_t _ortho_scale;

// The first and the past-last dot of each row that is compared.
static int16_t _row_first[HEIGHT];
static int16_t _row_end[HEIGHT];

// The rectangle of the screen the step's portals take, its sides in it, in dots of the frame buffer (#1016).
static int32_t _rect_left;
static int32_t _rect_right;
static int32_t _rect_top;
static int32_t _rect_bottom;

static fix16_t
_units(int32_t units)
{
	return fix16_int32_from(units);
}

static void
_rotation_random(fix16_mat33_t *rotation, uint32_t tilt)
{
	fix16_mat33_t turned;

	fix16_mat33_identity(rotation);
	fix16_mat33_x_rotate(rotation, (angle_t)((random_next() % (2 * tilt)) - tilt), &turned);
	fix16_mat33_y_rotate(&turned, (angle_t)((random_next() % (2 * tilt)) - tilt), rotation);
	fix16_mat33_z_rotate(rotation, (angle_t)random_next(), &turned);
	*rotation = turned;
}

// Half of what the view is across at a depth.
static fix16_t
_half_width(fix16_t depth)
{
	// At scale s a unit is 352^2 / (224 s) dots (libmic3d's display.c), so 176 dots are about a third of s.
	return _orthographic ? (_ortho_scale / 3) : depth;
}

static void
_meshes_place(void)
{
	for (uint32_t m = 0; m < HIDE_MESHES; m++) {
		const fix16_t extent = random_fix16(_units(1), _units(12));

		for (uint32_t i = 0; i < HIDE_POINTS; i++) {
			_points[m][i].x = random_fix16(-extent, extent);
			_points[m][i].y = random_fix16(-extent, extent);
			_points[m][i].z = random_fix16(-extent, extent);
		}
		mesh_bound_make(&_meshes[m]);

		fix16_vec3_t view;
		const fix16_t depth = random_fix16(_units(10), _units(FAR_UNITS - 10));
		const fix16_t side = _half_width(depth);

		view.x = random_fix16(-side, side);
		view.y = random_fix16(-side, side);
		view.z = -depth;

		_rotation_random(&_worlds[m].rotation, 0x8000);
		fix16_mat33_vec3_mul(&_back, &view, &_worlds[m].translation);
	}
}

// A quad of the step: square to the view or at a slant, its half sides from least to most eighths of the view's half
// width at its depth, or, across the near plane, about the eye's own plane.
static void
_quad_place(quad_t *quad, bool facing, bool across_near, int32_t least, int32_t most, bool occluder)
{
	fix16_mat33_t turn;
	fix16_vec3_t half;

	const fix16_t depth = across_near ? random_fix16(_units(-2), _units(6)) :
	    random_fix16(_units(FAR_UNITS / 12), _units(FAR_UNITS / 2));
	const fix16_t side = across_near ? _units(20) : _half_width(depth);

	_rotation_random(&turn, facing ? 1 : 0x2000);
	if (facing) {
		// About the axis alone.
		const fix16_t cosine = turn.row[0].x;
		const fix16_t sine = turn.row[0].y;

		fix16_mat33_identity(&turn);
		turn.row[0].x = cosine;
		turn.row[0].y = sine;
		turn.row[1].x = -sine;
		turn.row[1].y = cosine;
	}

	half.x = fix16_mul(side / 8, random_fix16(_units(least), _units(most)));
	half.y = fix16_mul(side / 8, random_fix16(_units(least), _units(most)));

	quad->middle.x = across_near ? 0 : random_fix16(-(side / 4) * 3, (side / 4) * 3);
	quad->middle.y = across_near ? 0 : random_fix16(-(side / 4) * 2, (side / 4) * 2);
	quad->middle.z = -depth;
	quad->normal = turn.row[2];

#ifdef MIC3D_HIDE_CONTROL
	const fix16_t scale = occluder ? FIX16(HIDE_CONTROL_OCCLUDER) : FIX16(HIDE_CONTROL_PORTAL);
#else
	const fix16_t scale = FIX16(1.0f);
	(void)occluder;
#endif

	for (uint32_t i = 0; i < CORNERS; i++) {
		const fix16_t u = ((i == 0) || (i == 3)) ? -half.x : half.x;
		const fix16_t v = (i < 2) ? -half.y : half.y;
		fix16_vec3_t given;

		fix16_vec3_t from;
		from.x = fix16_mul(turn.row[0].x, u) + fix16_mul(turn.row[1].x, v);
		from.y = fix16_mul(turn.row[0].y, u) + fix16_mul(turn.row[1].y, v);
		from.z = fix16_mul(turn.row[0].z, u) + fix16_mul(turn.row[1].z, v);

		quad->view[i].x = quad->middle.x + from.x;
		quad->view[i].y = quad->middle.y + from.y;
		quad->view[i].z = quad->middle.z + from.z;
		given.x = quad->middle.x + fix16_mul(from.x, scale);
		given.y = quad->middle.y + fix16_mul(from.y, scale);
		given.z = quad->middle.z + fix16_mul(from.z, scale);

		fix16_mat33_vec3_mul(&_back, &quad->view[i], &quad->world[i]);
		fix16_mat33_vec3_mul(&_back, &given, &quad->given[i]);
	}

	// A list and more nearer than it is: a tie in the sort would go by who came first.
	quad->paint_z = facing ? (quad->middle.z + ((_units(FAR_UNITS) / HIDE_SORT_LISTS) * 2)) : _units(-VIEW_UNITS / 16);
}

static bool
_quad_before_near(const quad_t *quad)
{
	// NEAR_LEVEL's plane, view distance / 2^(NEAR_LEVEL + 1) or nearer, and a slope of 4 at most, so that the corners'
	// screen points are ones the VDP1 takes.
	for (uint32_t i = 0; i < CORNERS; i++) {
		const fix16_t depth = -quad->view[i].z;

		if (depth < _units(VIEW_UNITS >> NEAR_LEVEL)) {
			return true;
		}
		if (!_orthographic && (((abs(quad->view[i].x)) / 3 > depth) || ((abs(quad->view[i].y)) / 3 > depth))) {
			return true;
		}
	}

	return false;
}

// Wholly behind the eye: nothing shows through it.
static bool
_quad_behind(const quad_t *quad)
{
	fix16_t least;
	least = INT32_MAX;

	for (uint32_t i = 0; i < CORNERS; i++) {
		least = min(least, quad->view[i].z);
	}

	return (least >= 0);
}

static void
_quad_project(quad_t *quad)
{
	fix16_mat43_t identity;
	xform_t xforms[CORNERS];

	fix16_mat43_identity(&identity);
	render_points_xform(&identity, quad->world, xforms, CORNERS);
	for (uint32_t i = 0; i < CORNERS; i++) {
		quad->screen[i].x = xforms[i].screen_point.x;
		quad->screen[i].y = xforms[i].screen_point.y;
	}
}

static void
_rows_none(void)
{
	for (uint32_t y = 0; y < HEIGHT; y++) {
		_row_first[y] = 0;
		_row_end[y] = 0;
	}
}

static void
_rows_whole(void)
{
	for (uint32_t y = 0; y < HEIGHT; y++) {
		_row_first[y] = 0;
		_row_end[y] = WIDTH;
	}
}

// The rows cut to what is inside a quad on the screen, a dot in from its sides.
static void
_rows_cut(const quad_t *quad)
{
	for (int32_t y = 0; y < HEIGHT; y++) {
		const int32_t row = y - (HEIGHT / 2);
		int32_t least = WIDTH;
		int32_t most = -WIDTH;
		bool above = false;
		bool below = false;

		for (uint32_t i = 0; i < CORNERS; i++) {
			const int16_vec2_t * const a = &quad->screen[i];
			const int16_vec2_t * const b = &quad->screen[(i + 1) % CORNERS];

			above = above || (a->y < row);
			below = below || (a->y > row);

			if ((min(a->y, b->y) <= row) && (max(a->y, b->y) >= row) && (a->y != b->y)) {
				const int32_t x = a->x + (((b->x - a->x) * (row - a->y)) / (b->y - a->y));

				least = min(least, x);
				most = max(most, x);
			}
		}

		if (!above || !below) {
			_row_end[y] = _row_first[y];
			continue;
		}
		_row_first[y] = max((int32_t)_row_first[y], least + (WIDTH / 2) + 2);
		_row_end[y] = max((int32_t)_row_first[y], min((int32_t)_row_end[y], most + (WIDTH / 2) - 1));
	}
}

static void
_rect_whole(void)
{
	_rect_left = 0;
	_rect_right = WIDTH - 1;
	_rect_top = 0;
	_rect_bottom = HEIGHT - 1;
}

// The rectangle cut to the one a quad's corners take.
static void
_rect_cut(const quad_t *quad)
{
	int32_t left = INT32_MAX;
	int32_t right = INT32_MIN;
	int32_t top = INT32_MAX;
	int32_t bottom = INT32_MIN;

	for (uint32_t i = 0; i < CORNERS; i++) {
		left = min(left, (int32_t)quad->screen[i].x);
		right = max(right, (int32_t)quad->screen[i].x);
		top = min(top, (int32_t)quad->screen[i].y);
		bottom = max(bottom, (int32_t)quad->screen[i].y);
	}

	_rect_left = max(_rect_left, left + (WIDTH / 2));
	_rect_right = min(_rect_right, right + (WIDTH / 2));
	_rect_top = max(_rect_top, top + (HEIGHT / 2));
	_rect_bottom = min(_rect_bottom, bottom + (HEIGHT / 2));
}

// The compared dots' hash (FNV-1a over 16-bit words), and how many a face drew, among them and outside the rectangle.
static uint32_t
_picture_hash(uint32_t *dots, uint32_t *outside)
{
	uint32_t h = 0x811C9DC5UL;

	*dots = 0;
	*outside = 0;
	for (uint32_t y = 0; y < HEIGHT; y++) {
		const volatile uint16_t * const row = (const volatile uint16_t *)(FRAME_BUFFER + (y * FRAME_BUFFER_PITCH));

		for (int32_t x = _row_first[y]; x < _row_end[y]; x++) {
			const uint32_t dot = row[x];

			h = (h ^ dot) * 0x01000193UL;
			*dots += (dot != 0);
		}
		for (int32_t x = 0; x < WIDTH; x++) {
			if ((x < _rect_left) || (x > _rect_right) || ((int32_t)y < _rect_top) || ((int32_t)y > _rect_bottom)) {
				*outside += (row[x] != 0);
			}
		}
	}

	return h;
}

static void
_occluder_paint(const quad_t *quad, uint32_t color)
{
	vdp1_cmdt_t cmdt;

	cmdt.cmd_ctrl = FACE_CTRL;
	cmdt.cmd_link = 0;
	cmdt.cmd_pmod = FACE_PMOD;
	cmdt.cmd_colr = color;
	cmdt.cmd_srca = 0;
	cmdt.cmd_size = 0;
	cmdt.cmd_grda = 0;
	cmdt.cmd_xa = quad->screen[0].x;
	cmdt.cmd_ya = quad->screen[0].y;
	cmdt.cmd_xb = quad->screen[1].x;
	cmdt.cmd_yb = quad->screen[1].y;
	cmdt.cmd_xc = quad->screen[2].x;
	cmdt.cmd_yc = quad->screen[2].y;
	cmdt.cmd_xd = quad->screen[3].x;
	cmdt.cmd_yd = quad->screen[3].y;
	render_cmdt_insert(&cmdt, quad->paint_z);
}

// The frame, and its picture: the list is drawn whole and read before the frame buffers change.
static uint32_t
_frame_draw(render_cull_t culls, uint32_t kind, const bool *drawn, uint32_t *dots, uint32_t *outside)
{
	const bool portals = (kind >= KIND_PORTAL);

	render_cull_set(culls);

	for (uint32_t q = 0; q < _quads_count; q++) {
		if (portals) {
			if (!render_portal_enter(_quads[q].given)) {
				RECORD[HIDE_W_CLOSED]++;
			}
		} else if (!render_occluder_add(_quads[q].given) && ((culls & RENDER_CULL_OCCLUDERS) != 0)) {
			RECORD[HIDE_W_REFUSED]++;
		}
	}

	for (uint32_t m = 0; m < HIDE_MESHES; m++) {
		if ((drawn == NULL) || drawn[m]) {
			render_mesh_xform(&_meshes[m], &_worlds[m]);
		}
	}

	for (uint32_t q = 0; q < _quads_count; q++) {
		if (portals) {
			render_portal_leave();
		} else {
			_occluder_paint(&_quads[q], OCCLUDER_COLOR + q);
		}
	}

	render_end();
	vdp1_sync_render();
	while (vdp1_transfer_status_get().cef == 0) {
	}

	const uint32_t hash = _picture_hash(dots, outside);

	vdp1_sync();
	vdp1_sync_wait();

	return hash;
}

// Of a slanted occluder: the meshes with a point on the eye's side of its plane, worked out here from their points.
static void
_front_find(bool *front)
{
	const quad_t * const quad = &_quads[0];
	const fix16_mat43_t * const camera = camera_matrix_get();
	const fix16_t facing = _orthographic ? -quad->normal.z : fix16_vec3_dot(&quad->normal, &quad->middle);

	for (uint32_t m = 0; m < HIDE_MESHES; m++) {
		front[m] = false;
		for (uint32_t i = 0; i < HIDE_POINTS; i++) {
			fix16_vec3_t world;
			fix16_vec3_t view;

			fix16_mat43_pos3_mul(&_worlds[m], &_points[m][i], &world);
			fix16_mat43_pos3_mul(camera, &world, &view);
			view.x -= quad->middle.x;
			view.y -= quad->middle.y;
			view.z -= quad->middle.z;

			fix16_t side = fix16_vec3_dot(&quad->normal, &view);

			side = (facing < 0) ? -side : side;
			// Past the products' steps.
			if (side < FIX16(-0.05f)) {
				front[m] = true;
			}
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static bool front[HIDE_MESHES];

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.erase_color.raw = 0;
	vdp1_env_set(&env);
	// The frame buffers change when they are asked to, once the picture has been read.
	vdp1_sync_interval_set(-1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t w = 0; w < HIDE_RECORD_WORDS; w++) {
		RECORD[w] = 0;
	}
	RECORD[HIDE_W_FIRST] = HIDE_STEPS;

	mic3d_init(&_workarea);
	random_seed(HIDE_SEED);

	for (uint32_t f = 0; f < HIDE_FACES; f++) {
		_polygons[f].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[f].flags.plane_type = PLANE_TYPE_DOUBLE;
		_polygons[f].flags.use_texture = false;
		for (uint32_t k = 0; k < CORNERS; k++) {
			_polygons[f].indices.p[k] = (f + (k * k) + k) % HIDE_POINTS;
		}
	}
	for (uint32_t m = 0; m < HIDE_MESHES; m++) {
		for (uint32_t f = 0; f < HIDE_FACES; f++) {
			_attributes[m][f].control.raw = FACE_CTRL;
			_attributes[m][f].draw_mode.raw = FACE_PMOD;
			_attributes[m][f].palette_data.raw = FACE_COLOR + (m * HIDE_FACES) + f;
		}
		_meshes[m].points = _points[m];
		_meshes[m].points_count = HIDE_POINTS;
		_meshes[m].polygons = _polygons;
		_meshes[m].attributes = _attributes[m];
		_meshes[m].polygons_count = HIDE_FACES;
	}

	for (uint32_t step = 0; step < HIDE_STEPS; step++) {
		const uint32_t kind = step % HIDE_KINDS;
		const bool portals = (kind >= KIND_PORTAL);
		fix16_mat43_t * const camera = camera_matrix_get();

		_orthographic = ((random_next() & 3) == 0);

		// The orthographic camera has no eye for a portal to be at: it frames there too.
		const bool across_near = ((random_next() % HIDE_NEAR_EVERY) == 0) && portals && !_orthographic;

		_ortho_scale = random_fix16(_units(100), _units(400));

		fix16_mat43_identity(camera);
		fix16_mat33_y_rotate(&camera->rotation, (angle_t)random_next(), &camera->rotation);
		fix16_mat33_transpose(&camera->rotation, &_back);

		camera_type_set(_orthographic ? CAMERA_TYPE_ORTHOGRAPHIC : CAMERA_TYPE_PERSPECTIVE);
		render_perspective_set(DEG2ANGLE(90.0f));
		render_orthographic_set(_ortho_scale);
		render_near_level_set(NEAR_LEVEL);
		render_far_level_set(FAR_LEVEL);
		render_sort_depth_set(_sort_lists, HIDE_SORT_LISTS);

		_meshes_place();
		_rows_whole();
		_rect_whole();

		_quads_count = ((kind == KIND_FACING) || (kind == KIND_NESTED)) ? 2 : 1;
		for (uint32_t q = 0; q < _quads_count; q++) {
			quad_t * const quad = &_quads[q];
			const bool near = across_near && (q == 0);

			do {
				_quad_place(quad, kind == KIND_FACING, near, portals ? 2 : 3, portals ? 7 : 8, !portals);
			} while (!near && _quad_before_near(quad));

			if (!near) {
				_quad_project(quad);
				if (portals) {
					_rows_cut(quad);
					_rect_cut(quad);
				}
			} else if (_quad_behind(quad)) {
				_rows_none();
			}
		}

		uint32_t dots_off;
		uint32_t dots_on;
		uint32_t outside_off;
		uint32_t outside_on;
		const render_mesh_stats_t * const stats = render_mesh_stats_get();

		const uint32_t off = _frame_draw(RENDER_CULL_FRUSTUM, kind, NULL, &dots_off, &outside_off);

		RECORD[HIDE_W_POINTS_OFF] += stats->points;
		RECORD[HIDE_W_OFF_COUNTED] += stats->occluders + stats->portals;
		RECORD[HIDE_W_KIND_DOTS + kind] += dots_off;

		const uint32_t on = _frame_draw(CULLS_ON, kind, NULL, &dots_on, &outside_on);

		RECORD[HIDE_W_POINTS] += stats->points;
		RECORD[HIDE_W_KIND_LEFT + kind] += portals ? stats->portals : stats->occluders;

		RECORD[HIDE_W_OUTSIDE] += outside_on;
		RECORD[HIDE_W_OUTSIDE_OFF] += outside_off;

		if ((off != on) || (dots_off != dots_on)) {
			RECORD[HIDE_W_DIFFERENT]++;
			RECORD[HIDE_W_KIND_DIFFERENT + kind]++;
			if (RECORD[HIDE_W_FIRST] == HIDE_STEPS) {
				RECORD[HIDE_W_FIRST] = step;
			}
		}

		if (kind == KIND_SLANTED) {
			_front_find(front);
			(void)_frame_draw(CULLS_ON, kind, front, &dots_on, &outside_on);
			for (uint32_t m = 0; m < HIDE_MESHES; m++) {
				RECORD[HIDE_W_FRONT] += front[m];
			}
			RECORD[HIDE_W_FRONT_LEFT] += stats->occluders;
		}

		RECORD[HIDE_W_STEPS]++;
	}

	RECORD[HIDE_W_DONE] = HIDE_DONE;

	vdp2_sprite_priority_set(0, SPRITE_HIDDEN);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" HIDE_TITLE);
	dbgio_printf("\x1b[3;1Hsteps:      %lu", (unsigned long)RECORD[HIDE_W_STEPS]);
	dbgio_printf("\x1b[4;1Hdifferent:  %lu, first %lu", (unsigned long)RECORD[HIDE_W_DIFFERENT],
	    (unsigned long)RECORD[HIDE_W_FIRST]);
	dbgio_printf("\x1b[5;1Hleft out:   %lu %lu %lu %lu", (unsigned long)RECORD[HIDE_W_KIND_LEFT],
	    (unsigned long)RECORD[HIDE_W_KIND_LEFT + 1], (unsigned long)RECORD[HIDE_W_KIND_LEFT + 2],
	    (unsigned long)RECORD[HIDE_W_KIND_LEFT + 3]);
	dbgio_printf("\x1b[6;1Hin front:   %lu of %lu left out", (unsigned long)RECORD[HIDE_W_FRONT_LEFT],
	    (unsigned long)RECORD[HIDE_W_FRONT]);
	dbgio_printf("\x1b[7;1Hpoints:     %lu of %lu", (unsigned long)RECORD[HIDE_W_POINTS],
	    (unsigned long)RECORD[HIDE_W_POINTS_OFF]);
	dbgio_printf("\x1b[8;1Houtside:    %lu of %lu", (unsigned long)RECORD[HIDE_W_OUTSIDE],
	    (unsigned long)RECORD[HIDE_W_OUTSIDE_OFF]);
	dbgio_printf("\x1b[27;1Hcomplete!");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
