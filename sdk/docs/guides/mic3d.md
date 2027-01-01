# Drawing in 3D

libmic3d turns meshes into a list of VDP1 commands: it moves each point, leaves out the faces that can't be seen,
sorts the rest by depth and hands the list to the chip. The VDP1 has no depth buffer. It draws in order, one face over
another, so the sort is what makes a scene look right, and a big face beside small ones can sort wrong.

`sdk/samples/viewer` is a whole program made of what follows.

## The model

The build converts an `.obj` with its materials and textures:

```
saturn_add_disc(mygame SOURCES main.c LIBRARIES mic3d)
saturn_add_asset(mygame car.obj FORMAT mesh)
```

It writes `car.h`, with a `mesh_t` called `car`, its faces' normals, and its textures if it has any.

## A mesh made in code

A program can fill a `mesh_t` itself: its points, its polygons and an attribute a polygon. This is a square, one face.

```c
#include <mic3d.h>

static const fix16_vec3_t points[4] = {
	FIX16_VEC3_INITIALIZER(-10.0, -10.0, 0.0), FIX16_VEC3_INITIALIZER(10.0, -10.0, 0.0),
	FIX16_VEC3_INITIALIZER(10.0, 10.0, 0.0), FIX16_VEC3_INITIALIZER(-10.0, 10.0, 0.0)
};

static const polygon_t polygons[1] = {
	{
		.flags = { .sort_type = SORT_TYPE_CENTER, .plane_type = PLANE_TYPE_DOUBLE },
		.indices = { .p = { 0, 1, 2, 3 } }
	}
};

static attribute_t attributes[1];
static mesh_t square;

void
square_make(void)
{
	attributes[0].control.command = COMMAND_TYPE_POLYGON;
	attributes[0].control.link_type = LINK_TYPE_JUMP_ASSIGN;
	attributes[0].palette_data.base_color = RGB1555(1, 31, 16, 0);

	square = (mesh_t){
		.points = points,
		.points_count = 4,
		.polygons = polygons,
		.attributes = attributes,
		.polygons_count = 1,
		.bound = { .radius = MESH_BOUND_NONE }
	};
}
```

`link_type` is how the VDP1 gets from a face's command to the next one, and libmic3d's order of the frame needs
`LINK_TYPE_JUMP_ASSIGN`. libmic3d writes it so, whatever a mesh says: the only other thing the field can do is leave a
face out of the picture, with `LINK_TYPE_SKIP_ASSIGN`.

## A face painted on another

A window on a wall or a stripe on a box is a face in the plane of another, and the sort has to leave it on top. Each
face goes in one of the sort's lists by its `sort_type`: `SORT_TYPE_MIN` takes its nearest corner, `SORT_TYPE_MAX` its
farthest, and `SORT_TYPE_CENTER` the mean of its first and third. In the same list, the face that comes first in the
mesh is on top.

So the painted face goes first with `SORT_TYPE_MIN`, and the one under it takes `SORT_TYPE_MAX`:

```c
#include <mic3d.h>

// Points 0 to 3 are the window's corners, and 4 to 7 the wall's
static const polygon_t wall_polygons[2] = {
	{ .flags = { .sort_type = SORT_TYPE_MIN }, .indices = { .p = { 0, 1, 2, 3 } } }, // the window: on top
	{ .flags = { .sort_type = SORT_TYPE_MAX }, .indices = { .p = { 4, 5, 6, 7 } } }  // the wall, under it
};
```

With `SORT_TYPE_CENTER` on both, the window is hidden from some sides, more of them the farther it is from the wall's
middle. The wall with `SORT_TYPE_MAX` counts as far as its farthest corner, so what is just behind a big one can show
over it: make the wall of smaller faces there.

## Starting it

The program gives the library its memory, and it is taken only once.

```c
#include <mic3d.h>

#define SORT_LISTS 256 // a power of two: the steps of depth the faces are sorted into

static workarea_mic3d_depth_values_t depth_values;
static workarea_mic3d_screen_points_t screen_points;
static workarea_mic3d_sort_singles_t sort_singles;
static workarea_mic3d_cmdts_t cmdts;
static workarea_mic3d_render_matrices_t render_matrices;
static workarea_mic3d_light_matrices_t light_matrices;
static workarea_mic3d_colors_t colors;
static workarea_mic3d_work_t work;

static workarea_mic3d_t workarea = {
	.depth_values = &depth_values,
	.screen_points = &screen_points,
	.sort_singles = &sort_singles,
	.cmdts = &cmdts,
	.render_matrices = &render_matrices,
	.light_matrices = &light_matrices,
	.colors = &colors,
	.work = &work
};

static sort_list_t sort_lists[SORT_LISTS];

void
scene_start(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE; // a face's colour is RGB
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, 6);

	mic3d_init(&workarea);
	vdp1_sync_interval_set(-1); // change the picture when the drawing ends, not in the middle of it

	render_perspective_set(DEG2ANGLE(90.0));
	render_near_level_set(7); // the near plane: the view distance halved 8 times
	render_far_level_set(1);  // the far plane: the view distance doubled once
	render_sort_depth_set(sort_lists, SORT_LISTS); // last: it reads both planes
	gst_set(VDP1_VRAM(0x7BFE0));
}
```

The view distance is half the screen's width over the tangent of half the angle: 160 units at 90 degrees on a screen
of 320 dots. So the call above sees from 0.6 to 320 units away. A model's size and the camera's place have to fit
that.

## A frame

Place the camera, build the model's matrix, draw, and close.

```c
#include <mic3d.h>

extern const mesh_t car; // car.h, from the build

static fix16_mat43_t car_world; // static: the library reads it until render_end

void
scene_draw(angle_t turn)
{
	const camera_t camera = {
		.position = FIX16_VEC3_INITIALIZER(0.0, 0.0, 200.0),
		.target = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0),
		.up = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0) // the model's Y goes up the screen
	};

	camera_lookat(&camera);

	fix16_mat43_identity(&car_world);
	fix16_mat33_y_rotate(&car_world.rotation, turn, &car_world.rotation);
	car_world.translation = FIX16_VEC3(0.0, 0.0, 20.0);

	render_mesh_xform(&car, &car_world);
	render_end();

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}
```

An `angle_t` is a whole turn in 65,536 steps, so it wraps by itself: add to it every frame and never correct it.

## Light

Flat lighting gives each face one colour, from its normal and up to three lights.

```c
#include <mic3d.h>

void
sun_set(void)
{
	const fix16_vec3_t direction = FIX16_VEC3_INITIALIZER(0.0, -1.0, 0.0); // a unit vector

	light_dir_set(0, &direction);
	light_color_set(0, RGB1555(1, 31, 31, 28));
	light_toggle(0, true);
	render_enable(RENDER_FLAGS_FLAT_LIGHTING);
}
```

`RENDER_FLAGS_LIGHTING` lights each corner, through a Gouraud table a face, and costs more memory and time. A face has
room for one table, so it takes one of flat lighting, corner lighting and the depth cue at a time.

## Many models at once

A list of models and their matrices is one call, `render_meshes_xform`, or two, `render_meshes_post` and
`render_meshes_wait`, when the program's own logic fills the first SH-2: the second one draws the whole list meanwhile.

```c
#include <mic3d.h>

extern const mesh_t road;          // road.h, from the build
extern const mesh_frames_t runner; // runner.h, from the build, with VIEW and FIXED
extern const mesh_fixed_t runner_fixed;
extern void logic_run(void); // the program's own, which leaves alone what the list is drawn from

static fix16_mat43_t road_world, runner_world;
static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 0)]; // or RUNNER_VECTORS
static render_mesh_instance_t scene[2];

void
scene_draw(uint32_t frame)
{
	scene[0] = (render_mesh_instance_t){ .mesh = &road, .world_matrix = &road_world };
	scene[1] = (render_mesh_instance_t){ .frames = &runner, .fixed = &runner_fixed, .frame = frame,
		.vectors = vectors, .world_matrix = &runner_world };

	render_cpus_set(RENDER_CPUS_SPLIT);
	render_meshes_post(scene, 2);
	logic_run();
	render_meshes_wait();
	render_end();
}
```

An entry is a still model (`mesh`), a frame of an animated one (`frames`, `frame` and the `vectors` it is worked out
in), or either of them drawn from its fixed lists (`fixed`). It gives the commands its own call gives, and several
entries may share their `vectors`. Between the post and the wait the program calls nothing of libmic3d, and doesn't
touch the `vectors`.
## A model of bones

A model animated by its points (`mesh_frames_t`) keeps every point of every frame. One of bones (`mic3d/bones.h`) keeps
its points once, each on one bone, and twelve numbers a bone and frame, so a figure with many animations fits, and a frame
can be a blend of two. It is lit in the shades of its palettes, which take no Gouraud table. It has a camera of its own
and needs no `mic3d_init`: it writes its commands in your memory, and `render_cmdts_insert` puts them among libmic3d's
meshes, all at one depth.

```c
#include <mic3d.h>
#include <mic3d/bones.h>

#define BONES 20
#define POINTS 312
#define FACES 442

extern const bones_mesh_t runner; // your program's: satasset doesn't write one yet (#1173)

static uint32_t room[BONES_ROOM_SIZE(BONES, POINTS, FACES) / sizeof(uint32_t)];
static vdp1_cmdt_t runner_cmdts[FACES];

void
runner_draw(int32_t frame) // 20.12: a frame and a half is BONES_ONE + (BONES_ONE / 2)
{
	static const int16_t light[4] = { 11 << 8, -500, -700, -600 }; // the middle shade, and where the light comes from
	static const bones_camera_t camera = {
		.turn = BONES_TURN_IDENTITY, .centre_x = 160, .centre_y = 112, .focal = 256, .near = 64
	};
	const bones_room_t memory = { .memory = room, .size = sizeof(room) };
	bones_pose_t pose = {
		.mesh = &runner, .light = light, .z = 400 << 8, .turn = BONES_TURN_IDENTITY,
		.scale = { BONES_ONE, BONES_ONE, BONES_ONE }, .shapes = BONES_SHAPES_ALL, .code = 0x0010, .darkest = 8
	};

	bones_pose_frame_set(&pose, 0, frame);

	const uint32_t count = bones_model_build(&memory, runner_cmdts, &camera, &pose, NULL);

	render_cmdts_insert(runner_cmdts, count, FIX16(-20.0));
}
```

For several figures that cross each other, or that stand on a ground, `bones_scene_init` makes one order of all their faces,
with both SH-2s: its example in the header is a whole frame. The scene's commands are your program's to put in VDP1 VRAM,
not libmic3d's list's.

## Sprites in the scene

A coin, a tree or a puff of smoke can be a picture that always faces the camera. Each one is a point, its sides from that
point in the scene's units, and a command that says which picture it is. libmic3d works out its size and puts it among the
faces by its depth.

```c
#include <mic3d.h>

extern const vdp1_cmdt_t coin_picture; // the program's own: mode, colours, character and size, 16 by 16 dots
extern fix16_mat43_t road_world;
static render_sprite_t coins[20];

void
coin_place(uint32_t i, const fix16_vec3_t *at)
{
	// 2 units across: from the first dot's centre to the last one's, half a dot less on each side
	coins[i] = (render_sprite_t){ .point = *at, .left = FIX16(-0.9375), .top = FIX16(-0.9375),
		.right = FIX16(0.9375), .bottom = FIX16(0.9375), .cmdt = &coin_picture };
}

void
coins_draw(void)
{
	render_sprites_xform(coins, 20, &road_world);
}
```

In a list of models they are an entry, `{ .sprites = coins, .sprites_count = 20, .world_matrix = &road_world }`, and in a
posted list the second SH-2 does them. Put that entry first: at the same depth what is given first is on top, and the
first SH-2 can then help with the models at the end of the list.

## Limits and costs

- A frame holds `CONFIG_MIC3D_CMDT_COUNT` commands, 2048, and a mesh a quarter of that many points.
- A textured face is a stretched picture. A big one near the camera bends: `render_subdivide_set` cuts it in pieces.
- `render_perspective_set` and the plane calls divide with the division unit. Don't call them from an interrupt.
- `render_cpus_set(RENDER_CPUS_SPLIT)` shares the work with the second SH-2.
- The VDP1 goes over a face's lines off the screen too. For long faces beside the camera, as a road's,
  `render_guard_set(255)` cuts them near the screen, and `render_guard_set(RENDER_GUARD_SCREEN)` at the screen's own
  sides: the VDP1 draws less, the CPU works a little more, and the texture of a cut face slides. It holds from the next
  mesh on.
- Each list starts by painting the rows that the V blank's erase doesn't reach. If your faces cover the lower part of the
  screen, `render_clear_end_set(row)` ends that polygon at the row where they start, and the VDP1 has that time back.
- `render_cull_set` leaves out whole meshes that can't be seen, and `render_mesh_stats_get` says how many it left out.
