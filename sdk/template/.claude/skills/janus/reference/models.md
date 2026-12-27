<!--
	Name:         models.md
	Description:  How to bring a 3D model into a project: the formats, the steps from a file to a drawn model, its pictures and
	              its costs, when a fixed side pays, and what is the person's to decide (#1051)
	Version:      0.1.0
	Created:      27-12-2026
	Modified:     27-12-2026
	Author:       Sebastian Toyos
-->

# Models: from a file to the screen, and what one costs

`satasset mesh` turns a model file into libmic3d's mesh at every build. Never write a converter, and never type points into
C. What a model looks like after it is **the person's to decide**: you bring choices, each with its picture and its cost, and
they pick.

## What it reads

| file | notes |
|---|---|
| `.obj` with its `.mtl` | triangles and quads; `Kd` colours, `map_Kd` PNG textures |
| `.gltf`, `.glb` | triangles; base colours and textures; animations of nodes and morph targets, not of bones (a skinned model is refused: bake it to a file a frame) |
| `.dae` (COLLADA) | triangles, polylists and polygons; materials by effect; the nodes' transforms |

A texture's part on a face is a rectangle of whole dots, a multiple of 8 wide: the VDP1 draws whole characters. What doesn't
fit is refused with the file and the line or element: tell the person which face it is, don't bend the file in silence. An
animation can be **a file a frame** with the same triangles, which any tool can export.

## The steps

1. **Put the files in the project** (`models/`, say), its pictures beside it. Nothing the build reads is outside the project.
2. **Say where it is seen from**, in a text file beside it, `runner.view`. Distances are in the model's units and the camera
   goes round the Y axis, turn 0 at +Z:
   ```
   distance 120
   height 40
   turn 30
   target 0 30 0
   fov 90 352
   light 0.48 -0.6 -0.64 24 23 20
   ```
   `distance`, `height` and `turn` take one value or a range, `turn 0 60`. `fov` is the angle and the dots it covers; `light`
   is its direction and its colour, each channel 0 to 31, three at most.
3. **Look at it converted**, before any code (`build` is there once the project is configured; satasset is in `<Janus>/bin`):
   ```
   satasset mesh models/runner.obj build/look.c build/look.h model --view models/runner.view --costs build/look.json --sheet build/look.png
   ```
   The sheet has a row a frame (four at most, the one that takes longest among them) and a column each: **the model as its file
   has it**, **drawn libmic3d's usual way**, and with `--fixed` **from its list**. Open it and look at it yourself first: a hole,
   a face over another it should be behind, or a picture turned is to be said, with the row.
4. **Offer choices** (below), let the person pick, and write what they picked in `CMakeLists.txt`, after `saturn_add_disc`:
   ```cmake
   saturn_add_asset(<project> models/runner.obj FORMAT mesh NAME model VIEW models/runner.view)
   ```
   and `LIBRARIES mic3d` in `saturn_add_disc` (`janus add mic3d`). The words are satasset's options in capitals:
   `FRAMES` with a file each, `ANIMATION`, `ANIMATION_FRAMES`, `FRAME_NORMALS`, `COLORS`, `OPTIMIZE`, `SORT`, `LEVEL_FACES`, `VIEW`,
   `FIXED`, `MAX_FACES`, `MAX_MS`; `share/janus/cmake/saturn.cmake` says what each takes.
5. **Draw it**: the program at the end of this page. Build, `janus run`, and compare `build/run/frame.png` with the sheet.
6. **Give it a budget** once the person agreed to one: `MAX_FACES 60 MAX_MS 1.5`. A build that goes over fails, and says the
   frame and its figures.

## What it costs

`--costs` writes it, and so does every build, in `build/<preset>/<project>.assets/model.costs.json`:

| key | what |
|---|---|
| `points`, `faces` | of the converted model; two triangles that make a quad are one face |
| `bytes` | `model` and `vectors` in work RAM, `vdp1_vram` for the characters and tables, `commands` for a frame's command tables, `colour_ram` |
| `drawn` | which way the program draws it: `usual`, or `list` with `FIXED` |
| `worst` | the frame with the most `commands`, and the ones that take the `vdp1` and the `master` longest |
| `frames` | each one's place, and for `usual` and `list`: `commands`, the `polygons` of them, with no texture, `dots` (one covered twice counts twice), `vdp1_ms`, `master_ms`, `dots_wrong` |
| `field_ms` | what there is: 16.68 ms at 60 pictures a second, 33.37 at 30, for **everything** the game draws |

- They are **estimates**. `sources` says where each figure is from: the VDP1's times are measured on a console, the master
  SH-2's on the native emulator. **`null` is not known, not zero**: how much the slave SH-2 takes off the master is one.
- The VDP1 and the SH-2s work at the same time: the longer of the two is what a frame takes, not their sum.
- To **measure** a model, `saturn_add_model_cost(cost_runner models/runner.obj VIEW models/runner.view)` makes a disc that
  draws each frame, times both SH-2s and the VDP1, and shows them with the worst marked; it does the same on a console. Say
  *estimated* or *measured* with every figure you give.

## Choices worth offering

Convert once for each, with its own `--costs` and `--sheet`, and show them side by side:

| choice | options | what it trades |
|---|---|---|
| fewer commands | `--optimize none`, `pair`, `merge` (the default) | `merge` joins faces in one plane; a big face can sort badly beside small ones |
| colours of a texture | `--colors rgb`, `16`, `256` | 16 colours take a quarter of VRAM; the sheet shows what it loses |
| an animation's frames | `--animation walk --animation-frames 8` | memory by the frame: fewer are jumpier |
| its numbers | `--frame-bits 8` | half the bytes, and points moved by up to half a 255th of its size |
| far models | `--level-faces 60,30` | fewer faces far away |
| one side | `--fixed` | see below |

If none fits the budget, the model needs fewer faces, and which ones go is the person's to say. Don't drop faces yourself.

## When a fixed side pays

With `FIXED` satasset works out, for each frame, the faces that show from anywhere in the view, their order and their light, and
`render_fixed_xform` or `render_frame_fixed_xform` draws that list. It suits a camera that hardly turns: a character of a
side-scrolling game, a menu, a scene seen from one place.

- It takes the master SH-2 less: 29 % on the walker sample, over 60 degrees.
- It takes the VDP1 **more** when the range is wide, since every face that shows from any place of it is drawn: 45 % there.
  From one place it is about the same. Compare `list` with `usual` in the costs of **your** model.
- The light is fixed with it, and out of the range the picture is wrong: a debug build stops there
  (`mesh_fixed_camera_test` tells before).

## What isn't in this Janus yet

There is no window to edit a model in, and no file of decisions for its faces, one by one. The words above are all there is: when
the person wants a face kept or dropped by hand, it is done in their modelling tool and the file exported again.

## The program

The camera and the lights here are the view's, from the tables the header has with `SATASSET_VIEW`; a game puts its own.
With `FRAMES` or `ANIMATION` the header has `MODEL_FRAMES`, and the program walks them.

```c
#include <janus.h>
#include <mic3d.h>

#define SATASSET_VIEW
#include "model.h"

#define SORT_LISTS 256
#define NEAR_LEVEL 7
#define SPRITE_PRIORITY 6
// VDP1 VRAM past the command tables: the characters, then the Gouraud tables, on their 8 bytes
#define CHARACTERS 0x10000UL
#ifndef MODEL_CHARACTERS_SIZE
#define MODEL_CHARACTERS_SIZE 0
#endif
#define GOURAUDS (CHARACTERS + ((MODEL_CHARACTERS_SIZE + 7) & ~7UL))

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;
static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values, .screen_points = &_screen_points, .sort_singles = &_sort_singles, .cmdts = &_cmdts,
	.render_matrices = &_render_matrices, .light_matrices = &_light_matrices, .colors = &_colors, .work = &_work
};
static sort_list_t _sort_lists[SORT_LISTS];
static fix16_mat43_t _world;
#ifdef MODEL_FRAMES
#define FIELDS_A_FRAME 4
static fix16_vec3_t _vectors[MODEL_VECTORS];
#endif

static void
_model_place(void)
{
#ifdef MODEL_TEXTURES
	const vdp1_vram_t characters = VDP1_VRAM(CHARACTERS);

	for (uint32_t w = 0; w < (MODEL_CHARACTERS_SIZE / sizeof(uint16_t)); w++) {
		((volatile uint16_t *)characters)[w] = model_characters[w];
	}
#if defined(MODEL_PALETTE_COLORS) || defined(MODEL_LOOKUP_TABLES)
	tlist_mesh_place(model_textures, MODEL_TEXTURES, model_attributes, MODEL_POLYGONS, characters, 0);
#else
	tlist_mesh_place(model_textures, MODEL_TEXTURES, NULL, 0, characters, 0);
#endif
	tlist_set(model_textures, MODEL_TEXTURES);
#ifdef MODEL_PALETTE_COLORS
	for (uint32_t c = 0; c < MODEL_PALETTE_COLORS; c++) {
		((volatile uint16_t *)VDP2_CRAM(0))[c] = model_palette[c];
	}
#endif
#endif
#ifdef MODEL_GOURAUDS
	for (uint32_t w = 0; w < (sizeof(model_gourauds) / (sizeof(uint16_t))); w++) {
		((volatile uint16_t *)VDP1_VRAM(GOURAUDS))[w] = ((const uint16_t *)model_gourauds)[w];
	}
#endif
	gst_set(VDP1_VRAM(GOURAUDS));
}

static void
_view_place(void)
{
	const int32_t * const place = model_view_places[0];
	const camera_t camera = {
		.position = { .x = place[0], .y = place[1], .z = place[2] },
		.target = { .x = place[3], .y = place[4], .z = place[5] },
		// With this up the model's +Y is up the screen
		.up = { .x = FIX16(0), .y = FIX16(-1), .z = FIX16(0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
	for (uint32_t l = 0; l < MODEL_VIEW_LIGHTS; l++) {
		const int32_t * const light = model_view_lights[l];
		const fix16_vec3_t direction = { .x = light[0], .y = light[1], .z = light[2] };

		light_dir_set(l, &direction);
		light_color_set(l, RGB1555(1, light[3], light[4], light[5]));
		light_toggle(l, true);
	}
	render_flags_set((MODEL_VIEW_LIGHTS > 0) ? RENDER_FLAGS_FLAT_LIGHTING : RENDER_FLAGS_NONE);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 5, 7, 11));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp1_sync_interval_set(-1);
	vdp2_sync();
	vdp2_sync_wait();

	mic3d_init(&_workarea);
	_model_place();
	render_perspective_set(MODEL_VIEW_ANGLE);
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(MODEL_VIEW_FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	fix16_mat43_identity(&_world);
	_view_place();

	for (uint32_t field = 0; true; field++) {
#ifdef MODEL_FRAMES
		const uint32_t frame = (field / FIELDS_A_FRAME) % MODEL_FRAMES;
#if MODEL_VIEW_FIXED
		render_frame_fixed_xform(&model, &model_fixed, frame, _vectors, &_world);
#else
		render_frame_xform(&model, frame, _vectors, &_world);
#endif
#elif MODEL_VIEW_FIXED
		render_fixed_xform(&model, &model_fixed, 0, &_world);
#else
		render_mesh_xform(&model, &_world);
#endif
		render_end();
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}
```
