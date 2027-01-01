<!--
	Name:         mic3d.md
	Description:  libmic3d's calls, one line each, to find the one a task needs (#52); drafted from the headers by the
	              local worker and read against them
	Version:      0.15.0
	Created:      17-12-2026
	Modified:     29-12-2026 (0.13.0: models of bones, #1162; 0.14.0: a loose quad or sprite, #1190;
	              0.15.0: points that quads share),
	              28-12-2026 (0.12.0: the limit at the sides, #1124),
	              27-12-2026 (0.10.0, 0.11.0), 25-12-2026 (0.9.0), 24-12-2026 (0.7.0, 0.8.0),
	              22-12-2026 (0.2.0: model_view_t's rotation_transposed, #670)
	Author:       Sebastian Toyos
-->

# libmic3d: the calls

From `mic3d/mic3d.h`, `mic3d/types.h`, `mic3d/model_draw.h`, `mic3d/bones.h`, `mic3d/texture_set.h`, `mic3d/subdivide_auto.h` under `<Janus>/sh2eb-elf/include/`. This page finds the call; **the header is the reference** for
using it (its limits, its cost, which chip it touches, and what it asserts on).

## Initialization & Camera

- `mic3d_init(workarea_mic3d_t *workarea)` — Initializes the work area; buffers must be non-NULL and correctly aligned.
- `camera_type_set(camera_type_t type)` — Sets the camera to `CAMERA_TYPE_ORTHOGRAPHIC` or `CAMERA_TYPE_PERSPECTIVE`.
- `camera_lookat(const camera_t *camera)` — Builds the full camera matrix from position, target, and up vector. Uses DIVU; not from an interrupt handler.
- `camera_moveto(const camera_t *camera)` — Moves the camera position, keeping its current rotation.
- `camera_matrix_get()` — Returns the renderer's current `fix16_mat43_t` camera matrix.

## CPU Split & Performance

- `render_cpus_set(render_cpus_t cpus)` — Sets `RENDER_CPUS_MASTER` (master only) or `RENDER_CPUS_SPLIT` (master + slave). If split is used, the job system must be initialized.
- `render_slave_perf_get()` — Returns a `cpu_perf_t *` with the slave's timing for the last frame, on the slave's own FRT.

## Render Flags & Projection

- `render_enable(render_flags_t flags)` — Turns on flags without clearing others.
- `render_disable(render_flags_t flags)` — Turns off flags without setting others.
- `render_flags_set(render_flags_t flags)` — Replaces all flags with the given value.
- `render_perspective_set(angle_t fov_angle)` — Sets the FOV for perspective projection. Uses DIVU; not from an interrupt handler.
- `render_view_distance_set(fix16_t distance)` — The perspective projection by its view distance, in the mode's dots, instead of an angle; held to what `render_perspective_set`'s angles give. Uses DIVU; not from an interrupt handler.
- `render_orthographic_set(fix16_t scale)` — Sets the scale factor for orthographic projection. Uses DIVU; not from an interrupt handler.
- `render_guard_set(uint32_t dots)` — How far from the middle of the screen a corner may go before the face is cut, from the next mesh on: `RENDER_GUARD_MAX` (1022) by default, down to the screen's own sides on each axis (`RENDER_GUARD_SCREEN`, 0). A nearer one saves VDP1 time on long faces beside the camera; a cut face's texture slides and it takes up to three commands.
- `render_clear_end_set(uint32_t row)` — The row where the clear polygon ends, for a program whose own faces cover the screen from there down: the display's height by default. A row the V blank's erase reaches leaves the polygon out, and the erase stays. Read by `render_end` and `render_list_send`; a change of display mode puts it back.
- `render_near_level_set(uint32_t level)` — Sets the sort list level for the near plane. Recalculates projection on display mode change.
- `render_far_level_set(uint32_t level)` — Sets the sort list level for the far plane. Recalculates projection on display mode change.
- `render_sort_depth_set(sort_list_t *sort_list_buffer, uint16_t count)` — Sets the sort list buffer and count (must be power of two). Uses DIVU; not from an interrupt handler.

## Frame & Command List

- `render_end()` — Finishes the frame: sorts accumulated commands, sets up VDP1 subroutine call, and sends the command list. Uses DIVU; not from an interrupt handler. Take a variable interval first (`vdp1_sync_interval_set(-1)`): in the automatic one, the default, the VDP1 draws the list every field and a list sent meanwhile comes out mixed with the last. Double-density interlace needs the automatic one, and there `render_end` waits for the VDP1 itself.
- `render_cmdt_count_get()` — Returns the number of commands the last `render_end` gave the VDP1 (0 before the first).
- `render_cmdt_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z)` — Inserts a command into the sort with screen bounds checking. Commands with four vertices are turned if vertex A is off-screen. Uses DIVU; not from an interrupt handler.
- `render_cmdt_nocheck_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z)` — Inserts a command without screen bounds checking. Uses DIVU; not from an interrupt handler.

## Mesh Rendering

- `render_mesh_xform(const mesh_t *mesh, const fix16_mat43_t *world_matrix)` — Transforms a mesh's vertices, culls faces, and accumulates VDP1 commands. Uses DIVU; not from an interrupt handler.
- `render_frame_xform(const mesh_frames_t *frames, uint32_t frame, fix16_vec3_t *vectors, const fix16_mat43_t *world_matrix)` — Draws a frame of a model animated by its points, which satasset makes from a file a frame (`saturn_add_asset(... FORMAT mesh FRAMES walk_1.dae walk_2.dae)`) or a glTF's `ANIMATION`. `vectors` is the program's, `<SYMBOL>_VECTORS` of them, free again when it returns. Uses DIVU; not from an interrupt handler.
- `render_between_xform(frames, from, to, part, vectors, world_matrix)` — The same, `part` (0 to `FIX16_ONE`) of the way from a frame to another, so few frames move smoothly.
- `mesh_frame_make(frames, frame, vectors, mesh)` / `mesh_between_make(frames, from, to, part, vectors, mesh)` — A frame as a `mesh_t` without drawing it: for one drawn more than once, or whose points the program reads.
- `render_fixed_xform(const mesh_t *mesh, const mesh_fixed_t *fixed, uint32_t frame, const fix16_mat43_t *world_matrix)` — Draws a model seen from one side from the list satasset worked out (`saturn_add_asset(... FORMAT mesh VIEW runner.view FIXED)` gives `<symbol>_fixed`): no cull, no sort and no light. All its faces take one place in the frame's order. Uses DIVU; not from an interrupt handler.
- `render_frame_fixed_xform(const mesh_frames_t *frames, const mesh_fixed_t *fixed, uint32_t frame, fix16_vec3_t *vectors, const fix16_mat43_t *world_matrix)` — The same for a frame of an animated model; there is none between two frames.
- `mesh_fixed_camera_test(const mesh_fixed_t *fixed, const fix16_mat43_t *world_matrix)` — True when the camera is where the lists are right; out of it, draw with `render_mesh_xform`. The two above assert it.
- `render_levels_xform(const mesh_levels_t *levels, const fix16_mat43_t *world_matrix, uint8_t *level)` — Draws the level of detail a model takes by the dots it is across on the screen, or nothing under its last level's. One `level` variable a model, 0 to start with, keeps it from flickering at a threshold (`margin`, 256ths). satasset makes the levels from one model: `saturn_add_asset(... FORMAT mesh LEVEL_FACES 100 40)` gives `<symbol>_levels`. Uses DIVU; not from an interrupt handler.
- `render_levels_pick(levels, world_matrix, level)` — The same choice, returning the mesh (NULL for none) without drawing it.
- `render_cull_set(render_cull_t culls)` — Which tests leave a whole mesh out before its points are transformed: `RENDER_CULL_ALL` (on from `mic3d_init`), `RENDER_CULL_NONE`, or `RENDER_CULL_FRUSTUM`, `RENDER_CULL_OCCLUDERS`, `RENDER_CULL_PORTALS` and `RENDER_CULL_PORTAL_FACES` together. A mesh is tested by the sphere in its `bound`; one with none (zeros) is never left out.
- `render_occluder_add(const fix16_vec3_t *corners)` — Says that a flat four-cornered face the program draws, in world space, hides what is behind it until `render_end`: meshes given later whose sphere is wholly behind it are left out. After the camera is placed, before the meshes; at most `CONFIG_MIC3D_OCCLUDERS_COUNT` a frame. Uses DIVU; not from an interrupt handler.
- `render_portal_enter(const fix16_vec3_t *corners)` / `render_portal_leave()` — Between them only meshes whose sphere shows inside the screen rectangle of an opening (four corners in the world) are transformed, and their faces are drawn inside it alone, by the VDP1's user clipping (the frame leaves its area set); portals nest. False when nothing shows through: skip the room, and leave the portal all the same. Uses DIVU; not from an interrupt handler.
- `render_mesh_stats_get()` — Returns the last frame's `render_mesh_stats_t`: meshes given, meshes left out, points transformed.
- `mesh_bound_make(mesh_t *mesh)` — Works out a mesh's bounding sphere from its points (satasset writes it for its own meshes). Slow: once, when the mesh is made.
- `render_point_xform(const fix16_mat43_t *world_matrix, const fix16_vec3_t *point, xform_t *xform)` — Projects a single world-space point. Past `int16_t` range, it is clamped. Uses DIVU; not from an interrupt handler.
- `render_sprites_xform(const render_sprite_t *sprites, uint32_t count, const fix16_mat43_t *world_matrix)` — Draws sprites that stand in the scene and face the camera: each has its `point`, its `left`, `top`, `right` and `bottom` from it in the scene's units (right and down are more, to the centres of its picture's first and last dots) and a `cmdt` with its mode, colour, character, size and flips. Sorted at the point's depth, the first given over the others; out of the sort lists or off the screen it is left out. Also a list's instance: `.sprites`, `.sprites_count`. Uses DIVU; not from an interrupt handler.
- `render_cmdts_depths_take(const fix16_t *depths, uint32_t count, vdp1_cmdt_t **cmdts)` — A command table of the frame's pool at each depth, for the program to write whole before `render_end`; NULL for a depth out of the sort lists. Returns how many there are.
- `render_points_xform(const fix16_mat43_t *world_matrix, const fix16_vec3_t *points, xform_t *xforms, uint32_t count)` — Projects an array of world-space points. Uses DIVU; not from an interrupt handler.

## Texture Subdivision

- `render_subdivide_set(fix16_t distance)` — Sets the distance threshold for subdividing textured faces. `RENDER_SUBDIVIDE_NEVER` (0) disables; `RENDER_SUBDIVIDE_ALWAYS` subdivides all.
- `tlist_set(const texture_t *textures, uint16_t count)` — Sets the texture list; NULL clears the count.
- `tlist_get()` — Returns the current texture list pointer.
- `tlist_mesh_place(texture_t *textures, uint32_t textures_count, attribute_t *attributes, uint32_t attributes_count, vdp1_vram_t vram_base, uint16_t color_bank)` — Gives a satasset mesh's textures, lookup tables and colour bank their places in VDP1 VRAM and colour RAM. Call once per place.
- `<mic3d/texture_set.h>`, more textures than VDP1 VRAM holds (`LIBRARIES mic3d layer2d`): they live in work RAM or the RAM cartridge and are loaded while they are drawn. What doesn't fit is drawn with a 32-byte version of itself; no frame waits or stops. A frame: `texture_set_frame_begin`, a `texture_set_mesh_need` a mesh, `texture_set_frame_load`, then the meshes. Lookup tables stay where the program put them.
- `texture_set_init(set, config)` — `texture_set_config_t`: the region, the `texture_t` list given to `tlist_set`, a `texture_source_t` (data, bytes) and two records a texture, `upload_max` bytes a frame. -1 when the region is too small.
- `texture_needs_make(mesh, needs, needs_max)` — Once a mesh: its textures and how much of it each covers. The mesh needs its sphere.
- `texture_set_mesh_need(set, mesh, needs, needs_count, world_matrix)` — The frame needs that mesh's textures, by its size on the screen. False when the mesh is out of view: it needn't be drawn.
- `texture_set_need(set, texture, dots)` — One texture, by the dots it covers; 0 dots loads it ahead, after every other.
- `texture_set_frame_load(set)` — Chooses, loads and writes the list. `texture_set_stats_get(set)` — needed, resident, loaded, loaded_bytes, evicted, small, delayed, no_room, bytes_used.
- `lamp_group_set(const lamp_table_t *tables, uint32_t count, vdp1_vram_t vram_base, uint32_t level)` — Gives a group of a mesh's baked lamps its level, 0 off to `LAMP_LEVEL_MAX` as baked: writes the group's lookup tables, a fixed count of words. Call it when the VDP1 isn't drawing: after `vdp1_sync_wait()`, before the next `vdp1_sync_render()`.
- `<mic3d/subdivide_auto.h>`, faces near the eye drawn in pieces with nothing prepared (`LIBRARIES mic3d layer2d`): each textured face in the fewest pieces that keep its texture within some dots (8) of where perspective puts it, the perspective camera's alone. Rows cost no memory; columns take a copy of the texture, made when a face first asks, in a region of VDP1 VRAM the program gives. No room: the face is drawn whole. Each piece is a command, and lit a Gouraud table: leave room for them.
- `subdivide_auto_init(pieces, config)` — `subdivide_auto_config_t`: the region and its records (`texture_cache_entry_t`), `copy_max` bytes a frame, `limit` dots, `columns_max` and `rows_max` (1, 2, 4 or 8); 0 is the default. -1 on a bad one.
- `render_subdivide_auto_set(pieces)` — From the next mesh on; it needs `render_subdivide_set` too, `RENDER_SUBDIVIDE_ALWAYS` or the farthest distance to look at. NULL turns it off. Textures with pieces of the program's (`tlist_pieces_set`) keep them.
- `subdivide_auto_changed(pieces, vram, size)` — The program writes other dots in a texture's place: before the frame's meshes. `subdivide_auto_stats_get(pieces)` — asked, copied, copied_bytes, no_room, delayed, bytes_used.
- `tlist_pieces_set(const texture_pieces_t *pieces, uint16_t count)` — Sets texture pieces by slot; NULL clears.
- `tlist_pieces_make(texture_pieces_t *pieces, const texture_t *texture, vdp1_cmdt_cm_t color_mode, uint32_t columns, uint32_t rows, vdp1_vram_t vram_base)` — Cuts a character into pieces. Asserts if columns/rows don't divide into whole dots. Returns bytes used.

## Lighting

- `light_gst_set(vdp1_gouraud_table_t *gouraud_tables, uint32_t count, vdp1_vram_t vram_base)` — Sets the Gouraud shading table pool for lighting.
- `light_dir_set(light_id_t id, const fix16_vec3_t *dir)` — Sets a light's direction vector (not normalized). `id` must be < `LIGHT_COUNT` (3).
- `light_color_set(light_id_t id, rgb1555_t color)` — Sets a light's RGB color (channels 0–31). `id` must be < `LIGHT_COUNT`.
- `light_toggle(light_id_t id, bool enabled)` — Turns a light on or off; keeps direction and color.
- `light_mesh_init(light_mesh_t *light_mesh, const mesh_t *mesh, const vdp1_gouraud_table_t *gourauds, attribute_t *attributes, uint32_t *weights, uint32_t points_count, vdp1_vram_t vram_base)` — Gives a mesh in one place up to 8 point lights (a place, a reach, a colour): a Gouraud table a face, over the baked ones (`gourauds`) or none. After `tlist_mesh_place`. Asserts on a face of palette numbers.
- `light_mesh_update(light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix, const light_point_t *points, uint32_t which)` — Works out the lights of `which` (a bit each) that moved or changed and writes the tables that did. Call it when the VDP1 isn't drawing, as `lamp_group_set`. Uses DIVU; not from an interrupt handler.
- `light_mesh_base_lights_set(light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix, vdp1_gouraud_table_t *gourauds)` — Puts the directional lights under the point ones, worked out by this call alone: once for a mesh and a sun that stand still.
- `light_mesh_xform(const light_mesh_t *light_mesh, const fix16_mat43_t *world_matrix)` — Draws the mesh with its point lights, in place of `render_mesh_xform`. Asserts on `RENDER_FLAGS_LIGHTING` and `RENDER_FLAGS_DEPTH_CUE`.
- `light_flat_rule_set(light_flat_rule_t rule, light_id_t id)` — Sets the flat lighting rule: `LIGHT_FLAT_RULE_SUM` (default, all lights) or `LIGHT_FLAT_RULE_ONE_LEVEL` (one light only).

## Depth Cueing

- `render_depth_cue_set(vdp1_vram_t gst_base, uint32_t count, fix16_t near, fix16_t far)` — Sets up depth cueing with evenly spread Gouraud tables. `gst_base` must be 8-byte aligned; `count` must not be zero.
- `render_depth_cue_shift_set(vdp1_vram_t gst_base, fix16_t near, uint32_t range_log2, uint32_t levels_log2)` — Sets depth cueing by a shift. `levels_log2` at most 16.

## Gouraud Shading Tables (Manual)

- `gst_set(vdp1_vram_t vram_base)` — Sets the VRAM base address for Gouraud tables.
- `gst_unset()` — Clears the Gouraud table base address.
- `gst_put(const vdp1_gouraud_table_t *gouraud_tables, uint32_t put_count)` — Copies Gouraud tables to the VRAM address set by `gst_set`.
- `gst_put_wait()` — Waits for transfers started by `gst_put`. Returns immediately if no pending transfers.

## Model Draw Types & Constants

- `MODEL_CORNERS` — 4; a face is a quad.
- `MODEL_FIX16_SHIFT` — 16; fixed-point shift.
- `MODEL_FIX16_FRACTION` — `0x0000FFFF`; fraction mask.
- `MODEL_WORD_CTRL`, `MODEL_WORD_PMOD`, `MODEL_WORD_COLR`, `MODEL_WORD_SRCA`, `MODEL_WORD_SIZE`, `MODEL_WORD_XA`, `MODEL_WORD_GRDA` — Word indices in a VDP1 command table.
- `MODEL_CORNER_WORDS` — 2; words per corner (x, y).
- `MODEL_PMOD_GOURAUD` — `0x0004`; CMDPMOD bit for Gouraud shading.
- `MODEL_DEPTH_CUE_TABLE_WORDS` — 4; words in a depth cue Gouraud table.
- `MODEL_DEPTH_CUE_TABLE_BYTES` — 8; bytes in a depth cue Gouraud table.
- `TEXTURE_SIZE(w, h)` — Packs width (8-dot units, high byte) and height (low byte) into a `uint16_t`.
- `TEXTURE_VRAM_INDEX(addr)` — Gives a VDP1 VRAM address's index in 8-byte units.
- `TEXTURE_PIECES_COLUMNS_MAX` — 8; max columns for texture pieces.

## Model Draw Types

- `model_point_t` — A point after the matrix: `view` (fix16_vec3_t), `x`, `y` (int16_t).
- `model_face_t` — A face: `normal` (fix16_vec3_t), `corners[4]` (uint16_t).
- `model_projection_t` — `MODEL_PROJECTION_PERSPECTIVE` or `MODEL_PROJECTION_SHIFT`.
- `model_cull_t` — `MODEL_CULL_NORMAL_POINT` or `MODEL_CULL_NORMAL_Z`.
- `model_depth_t` — `MODEL_DEPTH_PREVIOUS`, `MODEL_DEPTH_LEAST`, `MODEL_DEPTH_GREATEST`, `MODEL_DEPTH_MEAN`.
- `model_attribute_layout_t` — Describes where attribute fields are in bytes and which bits control what.
- `model_t` — A model: `points`, `points_count`, `faces`, `faces_count`, `face_bytes`, `attributes`, `attribute_bytes`, `layout`, `textures`, `texture_bytes`, `texture_words_at`.
- `model_depth_cue_t` — Depth cue config: `near`, `range_log2`, `levels_log2`, `table`, `last_key_top` (the range's last key takes the last level).
- `model_window_t` — A rectangle: `left`, `top`, `right`, `bottom` (int16_t).
- `model_view_t` — How a model is drawn: `matrix`, `projection`, `distance`, `distance_whole`, `cull`, `near`, `near_clip_shift`, `near_whole`, `near_clip_fraction`, `far`, `near_clip_window`, `light`, `light_tables` (a lit face with a texture gets a grey Gouraud table), `depth_cue`, `gouraud`, `least_z` (a nearer point is taken at that z), `placed`, `rotation_transposed` (the matrix's rotation given
  transposed, as a program that keeps row vectors holds it).
- `model_take_t` — Callback: `uint16_t *(*)(void *list, uint16_t key)`.
- `model_put_t` — Callback: `void (*)(void *list, uint16_t *command)`.
- `model_list_t` — Command list: `take`, `put`, `list`; and, 0 without them: `next` (the faces to draw, a part at a time), `row` (a part's commands in a row, no `take` for each) and `window` (`put` only for a command whose corner A is outside it).
- `model_part_t` — What `next` gives: `points_first`, `points_count`, `faces_first`, `faces_count`; `MODEL_PART_FACES` faces at most.
- `model_row_t` — What `row` gives: `command`, `bytes`, `key_word`, `number`.

## Model Draw Inline Functions

- `model_depth_cue_table(uint16_t color, uint16_t words[4])` — Fills a Gouraud table with one color at all four corners.
- `model_face_depth(model_depth_t rule, const fix16_t depths[4])` — Returns the face's depth by the rule (least, greatest, or mean).
- `model_face_key(fix16_t depth)` — Returns the depth's whole part (key), rounded down.
- `model_near_limit(const model_view_t *view, bool near_clip)` — Returns the near limit, shifted if `near_clip` is set.
- `model_depth_drawn(fix16_t depth, bool near_clip, const model_view_t *view)` — Returns true if the face's depth falls between near and far limits.
- `model_corners_outside(const model_point_t *const corners[4], const model_window_t *window)` — Returns true if all four corners are outside the window.
- `model_face_back(model_cull_t cull, const fix16_vec3_t *normal, const fix16_vec3_t *corner_a)` — Returns true if the face's back is seen.
- `model_shift_coord(fix16_t v)` — Shifts a coordinate right by 16, truncated to `int16_t`.

## Model Draw Functions

- `model_points_place(const model_t *model, const model_view_t *view)` — Places the model's points through the matrix and projection into `view->placed`. Returns true if one may be `MODEL_PLACED_REACH` dots or more from the center. Uses DIVU with perspective; not from an interrupt handler.
- `model_faces_draw(const model_t *model, const model_view_t *view, const model_list_t *list)` — `model_draw` without its first step: the faces, from points `model_points_place` placed.
- `model_draw(const model_t *model, const model_view_t *view, const model_list_t *list)` — Draws the model: places points, culls faces by depth and side, writes commands via `list->take`/`put`. Uses DIVU with perspective; not from an interrupt handler.

## Models of bones (mic3d/bones.h)

Its own camera, fixed point (places 24.8, turns 2.14) and memory; no `mic3d_init`. Its commands reach libmic3d's list by
`render_cmdts_insert`.

- `bones_mesh_t`, `bones_face_t`, `bones_anim_t`, `bones_texture_t` — The mesh, which the program makes (satasset doesn't yet).
- `bones_pose_t`, `bones_camera_t` — How and from where it is drawn; `BONES_TURN_IDENTITY`, `BONES_ONE`, `BONES_SHAPES_ALL`.
- `bones_pose_frame_set(pose, anim, frame)` — A frame of an animation, 20.12, blended between the kept ones.
- `bones_model_build(room, cmdts, camera, pose, behind)` — The commands in a row, the furthest first; `BONES_ROOM_SIZE()`.
- `bones_model_linked_build(room, cmdts, camera, pose, place, list)` — The same linked by depth; `BONES_LINKED_ROOM_SIZE()`.
- `bones_parts_set(parts, mesh)`, `bones_part_get(parts, mesh, shapes)` — The part of a mesh some of its shapes are in.
- `bones_turn_multiply(result, a, b)`, `bones_camera_place_get(place, camera, x, y, z)` — A turn after another; a place seen.
- `bones_scene_init(scene, config)` — Many models in one order of depth, made by both SH-2s; `BONES_SCENE_ROOM_SIZE()`.
- `bones_scene_begin`, `bones_scene_item_add`, `bones_scene_memory_take` — A picture's items, on the master.
- `bones_scene_work_begin`, `bones_scene_work`, `bones_scene_work_one`, `bones_scene_count_get` — A CPU's part.
- `bones_scene_model_add`, `bones_scene_cmdt_add`, `bones_scene_camera_set`, `bones_scene_bones_get`, `bones_scene_turned_add` — In an item.
- `bones_quad_build(cmdt, camera, corners, far)` — Four points of the world in a command's corners, by the models' camera; false if not seen.
- `bones_sprite_build(cmdt, camera, place, turn, box, far)` — A sprite's rectangle around a place, turned, or facing the camera with NULL.
- `bones_scene_quad_add(work, cmdt, corners)`, `bones_scene_sprite_add(work, cmdt, place, turn, box)` — The same into a scene, by depth.
- `bones_bone_set(bone, turn, place)` — A bone from a turn (16.16, a scale in it) and a place that are the eye's.
- `bones_points_project(to, camera, bone, points, count)`, `bones_point_project(point, camera)` — Points projected once (`bones_point_t`).
- `bones_scene_points_quad_add(work, cmdt, a, b, c, d, options, offset)` — A quad of four of them: cull by side, depth by mean or furthest, plus an offset.
- `bones_scene_link(scene, place, most, counts)` — The links that make the order, once both CPUs ended.

## Core Types (mic3d/types.h)

- `camera_type_t` — `CAMERA_TYPE_ORTHOGRAPHIC`, `CAMERA_TYPE_PERSPECTIVE`.
- `render_cpus_t` — `RENDER_CPUS_MASTER`, `RENDER_CPUS_SPLIT`.
- `render_flags_t` — Bitmask: `RENDER_FLAGS_NONE`, `RENDER_FLAGS_LIGHTING`, `RENDER_FLAGS_NO_CLEAR`, `RENDER_FLAGS_FLAT_LIGHTING`, `RENDER_FLAGS_DEPTH_CUE`, `RENDER_FLAGS_ALL`.
- `texture_slot_t` — `uint16_t`; texture slot index.
- `gst_slot_t` — `uint16_t`; Gouraud table slot index.
- `LIGHT_COUNT` — 3; number of lights.
- `light_id_t` — `uint8_t`; light index.
- `light_flat_rule_t` — `LIGHT_FLAT_RULE_SUM`, `LIGHT_FLAT_RULE_ONE_LEVEL`.
- `sort_list_t` — Linked list head: `uint16_t head`.
- `sort_type_t` — the depth a face is sorted by: `SORT_TYPE_MIN` its nearest corner, `SORT_TYPE_MAX` its farthest, `SORT_TYPE_CENTER` the mean of its first and third, `SORT_TYPE_BFR` the same as `SORT_TYPE_CENTER`. At one depth the face that comes first in the mesh is on top. A face painted on another goes before it with `SORT_TYPE_MIN`, and the one under it takes `SORT_TYPE_MAX`.
- `read_dir_t` — `READ_DIR_NORMAL`, `READ_DIR_H`, `READ_DIR_V`, `READ_DIR_HV`.
- `plane_type_t` — `PLANE_TYPE_SINGLE`, `PLANE_TYPE_DOUBLE`.
- `command_type_t` — `COMMAND_TYPE_SPRITE`, `COMMAND_TYPE_SCALED_SPRITE`, `COMMAND_TYPE_DISTORTED_SPRITE`, `COMMAND_TYPE_POLYGON`, `COMMAND_TYPE_POLYLINE`, `COMMAND_TYPE_LINE`.
- `link_type_t` — `LINK_TYPE_JUMP_NEXT`, `LINK_TYPE_JUMP_ASSIGN`, `LINK_TYPE_JUMP_CALL`, `LINK_TYPE_JUMP_RETURN`, `LINK_TYPE_SKIP_NEXT`, `LINK_TYPE_SKIP_ASSIGN`, `LINK_TYPE_SKIP_CALL`, `LINK_TYPE_SKIP_RETURN`.
- `indices_t` — Union of four `uint16_t` vertex indices (`p0`–`p3` or `p[4]`).
- `flags_t` — Packed: `sort_type` (3 bits), `plane_type` (1 bit), `use_texture` (1 bit).
- `polygon_t` — `flags` (flags_t), `indices` (indices_t).
- `attribute_t` — `control` (packed uint16_t), `draw_mode`, `palette_data` (union), `texture_slot`, `shading_slot`.
- `camera_t` — `target`, `up`, `position` (fix16_vec3_t each).
- `mesh_t` — `points`, `points_count`, `normals`, `polygons`, `attributes`, `polygons_count`, `polygon_normals`.
- `object_t` — `meshes`, `mesh_count`.
- `picture_t` — `data`, `data_size`, `width`, `height`, `palette_index`.
- `texture_t` — `vram_index`, `size`.
- `texture_pieces_t` — `vram_index`, `size`, `stride`, `columns`, `rows`.
- `palette_t` — `data`, `data_size`.
