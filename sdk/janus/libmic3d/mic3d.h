/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_H_
#define _MIC3D_H_

/**
 * @file
 * @brief Declares the libmic3d interface for camera setup, mesh and command rendering, texture lists, lighting, depth
 * cueing, and Gouraud shading on the Sega Saturn VDP1.
 */

#include <cpu/perf.h>

#include <mic3d/config.h>
#include <mic3d/types.h>
#include <mic3d/sizes.h>
#include <mic3d/workarea.h>
#include <mic3d/shade_rules.h>
/* A model drawn into the program's own command list (#586), beside
 * render_mesh_xform and without its state: model_draw and model_points_place,
 * with their options, each stated by its arithmetic in mic3d/model_draw.h:
 *
 *   model_view_t's projection  MODEL_PROJECTION_PERSPECTIVE (gamemath's
 *                              math3d_view_point_project) or _SHIFT (one unit
 *                              one dot), distance_whole its distance's
 *                              fraction cleared
 *   model_view_t's cull        a face's back by its turned normal dotted with
 *                              its corner A (MODEL_CULL_NORMAL_POINT) or by
 *                              its z (MODEL_CULL_NORMAL_Z)
 *   an attribute's depth rule  MODEL_DEPTH_LEAST, _GREATEST, _MEAN of its
 *                              corners, or _PREVIOUS, the face before's key
 *   near, far, near_clip_shift a face kept by its key alone, the near limit
 *                              shifted by near_clip_shift for a face with the
 *                              near clip bit; near_whole the near limit's
 *                              whole part, near_clip_fraction a near-clip
 *                              face's key with its fraction, near_clip_window
 *                              a near-clip face with its four corners outside
 *                              it left out (model_depth_drawn)
 *   model_list_t               the command written in the memory the program's
 *                              list gives (draw_list_work_drawn, liblayer2d)
 *
 * with one light's level and the depth cue by a shift (#580) for the faces
 * whose bits ask. The model's records are read where the program's layout
 * says (model_attribute_layout_t). render_mesh_xform doesn't call them, and
 * what it draws is as it was */
#include <mic3d/model_draw.h>

/**
 * Packs a texture's width and height into a 16-bit value: the width in 8-dot units in the high byte, the height in the
 * low byte.
 */
#define TEXTURE_SIZE(w, h)       ((uint16_t)((((w) >> 3) << 8) | ((h) & 255)))
/** Gives a VDP1 VRAM address's index in 8-byte units, for a Gouraud table slot or a character's VRAM address. */
#define TEXTURE_VRAM_INDEX(addr) ((uint16_t)((uintptr_t)(addr) >> 3))

__BEGIN_DECLS

/* libmic3d draws in the display mode the VDP2 has set
 * (vdp2_tvmd_display_res_set), and takes it up by itself when that changes
 * between frames (#111): the screen's size, its centre, which is the origin,
 * its edges, the projection, and the rows the VDP1's erase doesn't reach.
 * vdp2_tvmd_display_res_get gives that size, but on the exclusive monitor,
 * where the VDP1's screen is 320x240 or 352x240, each of its dots doubled.
 *
 * A dot is half as wide at 640 and 704 as at 320 and 352, and half as tall in
 * double-density interlace. The projection allows for it: it is set in units,
 * dots of the shape they have at 320 and 352 outside that interlace, so a
 * finer mode draws the same picture with more dots, with the same near and far
 * planes. render_point_xform's and render_points_xform's screen points are in
 * the mode's dots, and so are the commands a program inserts; their
 * depth_value, with the perspective camera, is in those of the way that has
 * more.
 *
 * The program sets the frame buffer the mode takes (vdp1_env_set): the 8-bit
 * one at 640 and 704, the 16-bit one at 320 and 352, and on the exclusive
 * monitor the HDTV one, with an erase area of its 320x240 or 352x240. Any
 * other, or a rotated one, stops on an assert at the frame's first command. So
 * does what an 8-bit frame buffer can't draw: a face or command with Gouraud
 * shading or another colour calculation, with a character in the RGB colour
 * mode or, with no character, with an RGB colour. Double-density interlace
 * takes Janus's automatic interval (vdp1_sync_interval_set(0), the default),
 * where every field draws its own lines of the same list: the program puts it
 * once, as in any other mode. There render_end waits for the VDP1 to draw the
 * field before it sends the list (vdp1_sync_draw_wait, #890), so a field is of
 * one list. A list the VDP1 can't draw in a field, with the time to send the
 * next one, still comes out mixed, and cut short besides: a program there keeps
 * its lists under a field. Measured on the native (tests/mic3d's mode 2, 320x448):
 * with a list of over a field, 32 to 120 dots of each field on screen change with
 * the moment the list is sent; with one of 84,000 cycles, none
 *
 * In that automatic interval the VDP1 draws the list in its VRAM again at
 * every change of frame buffers (PTMR 10B, ST-013-R3 4.3, p. 44), fetching it
 * as it draws (4.6, p. 53), and render_end sends the next list as soon as it
 * is made: a list that changes from frame to frame comes out half one and half
 * the other in the field it was sent in, faces gone, twice or out of place
 * (#889). A program whose list changes takes a variable interval
 * (vdp1_sync_interval_set(-1), demo3d's and libgame2d's), where the drawing
 * starts once a list and vdp1_sync_wait returns after the change. Its meshes
 * (render_mesh_xform) can go while the VDP1 draws the last list: they write
 * only work RAM, and render_end is what writes VDP1 VRAM, so vdp1_sync_wait
 * goes between the last mesh and render_end (#891, demo3d's loop), but with
 * render_two_lists_set (#1142) */

/** A frame holds as many commands (one for each face drawn, each quad of a cut
 * one, each piece and each command inserted) as the smaller of two limits
 * (#372). The program's command table region (vdp1_vram_partitions_set, before
 * the frame's first command) holds its tables but the 3 of them libmic3d's
 * preamble takes: 2045 of Janus's default 2048. The work area holds
 * CONFIG_MIC3D_CMDT_COUNT less one: 2047. One command more stops on an assert
 * that names the limit and its size
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * A division's overflow doesn't stop the program by itself (#1192). libmic3d has an assert for it, the DIVU's
 * overflow handler, and sets it only on a CPU whose DIVU interrupt level the program raised before (#1198): on the
 * master, cpu_divu_interrupt_priority_set(1) and then mic3d_init; on the slave,
 * cpu_divu_interrupt_priority_set(15) from a job of CPU_JOB_SLAVE before the first mesh drawn split, since its jobs
 * run with the mask at 14. At level 0, as a reset and the BIOS leave it, libmic3d leaves the DIVU's interrupt as it
 * is, and an overflowed quotient is the saturated one (SH7604 hardware manual 10.3.3, p. 293), the program's own
 * divisions' too. With the level raised, libmic3d's handler takes the place of the program's, here on the master
 * and at each of its jobs on the slave, and valid scenes reach it: a point on the camera's plane (z of 0, or nearer
 * to it than 1/32768 of the screen's distance) overflows its projection, though the near plane cuts it afterwards.
 * Lowering the level later leaves the interrupt on in DVCR: cpu_divu_ovfi_clear gives the saturation back
 *
 * @param workarea The work area to initialize; its buffers must be non-NULL and correctly aligned.
 *
 * ### Example
 * @code{.c}
 * // One static pool per field of the work area, each of the type mic3d/workarea.h sizes and aligns:
 * // libmic3d keeps them for the whole run.
 * static workarea_mic3d_depth_values_t depth_values;
 * static workarea_mic3d_screen_points_t screen_points;
 * static workarea_mic3d_sort_singles_t sort_singles;
 * static workarea_mic3d_cmdts_t cmdts;
 * static workarea_mic3d_render_matrices_t render_matrices;
 * static workarea_mic3d_light_matrices_t light_matrices;
 * static workarea_mic3d_colors_t colors;
 * static workarea_mic3d_work_t work;
 * static workarea_mic3d_t workarea = {
 * 	.depth_values = &depth_values, .screen_points = &screen_points,
 * 	.sort_singles = &sort_singles, .cmdts = &cmdts, .render_matrices = &render_matrices,
 * 	.light_matrices = &light_matrices, .colors = &colors, .work = &work
 * };
 * mic3d_init(&workarea);
 * @endcode
 */
extern void mic3d_init(workarea_mic3d_t *workarea);

/**
 * Sets the camera type used by the renderer.
 *
 * @param type The camera type to assign.
 *
 * ### Example
 * @code{.c}
 * camera_type_set(CAMERA_TYPE_PERSPECTIVE);
 * @endcode
 */
extern void camera_type_set(camera_type_t type);
/**
 * Builds the camera matrix from the camera's position, target and up vector: its rows are the view's axes, and its
 * translation takes the position to the origin. A camera_moveto() of the same camera after it changes nothing (#1170).
 *
 * Normalizes with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param camera The camera to look from; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * camera_t camera = { .target = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0), // the members' order, which C++ asks for
 * 	.up = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0), .position = FIX16_VEC3_INITIALIZER(0.0, 0.0, -10.0) };
 * camera_lookat(&camera);
 * @endcode
 */
extern void camera_lookat(const camera_t *camera);
/**
 * Moves the camera to the given position, keeping its current rotation: less work than camera_lookat() for a camera that
 * doesn't turn.
 *
 * @param camera The camera whose position to move to; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * camera_t camera = { .target = FIX16_VEC3_INITIALIZER(0.0, 0.0, 0.0), // the members' order, which C++ asks for
 * 	.up = FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0), .position = FIX16_VEC3_INITIALIZER(0.0, 0.0, -10.0) };
 * camera_moveto(&camera);
 * @endcode
 */
extern void camera_moveto(const camera_t *camera);
/**
 * Returns the renderer's camera matrix: camera_lookat builds it whole, camera_moveto only sets its translation, keeping
 * its rotation.
 *
 * @return The renderer's camera matrix.
 *
 * ### Example
 * @code{.c}
 * fix16_mat43_t *cam = camera_matrix_get();
 * @endcode
 */
extern fix16_mat43_t *camera_matrix_get(void);

/** RENDER_CPUS_SPLIT posts the slave's part of each mesh's points, and then
 * of its faces (#871), half of each unless the program's build says otherwise
 * (CONFIG_MIC3D_SPLIT_POINTS_SHARE, CONFIG_MIC3D_SPLIT_FACES_SHARE), as a job of
 * Janus's job system (cpu/job.h, #49), which shares the slave with the
 * program's own jobs. If the program hasn't started it (cpu_jobs_init),
 * RENDER_CPUS_SPLIT does, and the job system then keeps cpu_dual's entries and
 * notifications: RENDER_CPUS_MASTER only stops posting and gives nothing back,
 * so a program that also wants the slave gives it jobs, and sets no entry of
 * its own (cpu_dual_slave_set) after this. While a mesh is drawn split the slave
 * must be one of the job system's workers (cpu_jobs_workers_set); if the job
 * table is full, drawing it first does the program's jobs, some of them on
 * the master (cpu_jobs_wait)
 *
 * Where the program raised the slave's DIVU level (mic3d_init), each of libmic3d's jobs sets the slave's overflow
 * handler to its own (#1168), over one the program set there or another copy of libmic3d's (an overlay's, #1155)
 *
 * @param cpus The CPU split mode to use for mesh rendering.
 *
 * ### Example
 * @code{.c}
 * cpu_jobs_workers_set(CPU_JOB_CPUS); // the slave among the job system's workers
 * render_cpus_set(RENDER_CPUS_SPLIT);
 * @endcode
 */
extern void render_cpus_set(render_cpus_t cpus);
/** The slave's time for libmic3d's work in the last frame (up to the last
 * render_end), on the slave's own FRT: read with cpu_perf_ticks_get or
 * cpu_perf_us_get
 *
 * @return The slave's timing for the last frame, on the slave's own FRT.
 *
 * ### Example
 * @code{.c}
 * render_end();
 * const cpu_perf_t *slave = render_slave_perf_get();
 * uint32_t slave_ticks = cpu_perf_ticks_get(slave);
 * @endcode
 */
extern const cpu_perf_t *render_slave_perf_get(void);

/**
 * Turns on the given render flags without changing the others.
 *
 * @param flags The flags to add.
 *
 * ### Example
 * @code{.c}
 * render_enable(RENDER_FLAGS_FLAT_LIGHTING);
 * @endcode
 */
extern void render_enable(render_flags_t flags);
/**
 * Turns off the given render flags without changing the others.
 *
 * @param flags The flags to clear.
 *
 * ### Example
 * @code{.c}
 * render_disable(RENDER_FLAGS_DEPTH_CUE);
 * @endcode
 */
extern void render_disable(render_flags_t flags);
/**
 * Replaces all render flags with the given value.
 *
 * @param flags The new set of flags.
 *
 * ### Example
 * @code{.c}
 * render_flags_set(RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE);
 * @endcode
 */
extern void render_flags_set(render_flags_t flags);
/**
 * Sets the field of view angle for the perspective projection.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * The view distance it takes is (width / 2) / tan(fov_angle / 2) in the mode's dots, with the angle clamped to 20 to
 * 120 degrees, within 0.0096 % of that (math3d_view_distance_calc, #1210): under 0.09 dots on 352, twice that where a
 * dot is half a unit (640 and 704). A program that has its distance takes it with render_view_distance_set.
 *
 * @param fov_angle The angle the screen's width takes, an angle_t (65,536 a turn) under a half turn.
 *
 * ### Example
 * @code{.c}
 * render_perspective_set(DEG2ANGLE(90.0));
 * @endcode
 */
extern void render_perspective_set(angle_t fov_angle);
/**
 * Sets the perspective projection by its view distance (#1210), for a program that already has it: the distance from the
 * eye to the screen in the mode's dots, 16.16. With it, a point at x dots off the eye's axis and as far ahead as the
 * distance is drawn x dots off the screen's middle. It takes render_perspective_set's place and that one takes it back;
 * a change of display mode keeps the dots. It is held to the distances render_perspective_set's angles give (about
 * 92.4 to 907 dots on 320, twice that on 640), and everything the projection gives (the near and far planes, the guard
 * and the culling) is worked out from it as from an angle's. Call render_near_level_set and render_far_level_set after
 * it, as after render_perspective_set.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param distance The distance, in dots, 16.16.
 *
 * ### Example
 * @code{.c}
 * // A program whose data was made for 216 dots at a distance of 1 unit
 * render_view_distance_set(FIX16(216.0));
 * @endcode
 */
extern void render_view_distance_set(fix16_t distance);
/**
 * Sets the scale factor for the orthographic projection.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param scale The scale in fixed point (16.16).
 *
 * ### Example
 * @code{.c}
 * render_orthographic_set(FIX16(1.0));
 * @endcode
 */
extern void render_orthographic_set(fix16_t scale);
/**
 * Sets the near plane: the view distance (half the screen's width over the tangent of half the angle, or
 * render_view_distance_set's, in units) halved level + 1 times. Call it after render_perspective_set.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param level 0 to 7: 7 at 90 degrees on 320 dots is 160 / 256, 0.625 units. A larger one is taken as 7.
 *
 * ### Example
 * @code{.c}
 * render_near_level_set(7);
 * @endcode
 */
extern void render_near_level_set(uint32_t level);
/** render_guard_set's default: a face is cut at the sides only where it doesn't fit a VDP1 command, whose coordinates
 * are 11 bits, -1024..1023 (VDP1 User's Manual ST-013-R3, §6.7, page 105). */
#define RENDER_GUARD_MAX 1022
/** render_guard_set's nearest limit: the screen's own sides, in whichever display mode. */
#define RENDER_GUARD_SCREEN 0
/**
 * Sets how far from the middle of the screen a face's corner may go out, in the mode's dots on each axis. The VDP1 goes
 * over a command's lines on the screen and off it, so a long face beside the camera, with a few dots on the screen and
 * its corners hundreds of dots off, costs it far more than what is seen of it. With a nearer limit such a face goes out
 * as what is left of it within the limit.
 *
 * The program's default is RENDER_GUARD_MAX, and that or more is no limit but the command's own. On each axis the least
 * is the screen's own side, half the display's: 160 across and 112 down at 320x224. A lower value is taken as that on
 * the axis it is lower on, in each display mode, so RENDER_GUARD_SCREEN is the screen itself: what is left of every
 * face is then on it, and the VDP1 goes over no line of it that isn't seen.
 *
 * Which faces are drawn, which is on top and the depth cue's level are the same with any limit. What changes is inside
 * the faces that are cut, and on their edges:
 * - The texture slides: the VDP1 maps the whole of a character onto each quad and takes no texture coordinates, so each
 *   quad of what is left shows the whole picture, the way round it was in a face cut straight across. One that has to
 *   stay in place is modelled in shorter faces, or drawn as pieces of its character (tlist_pieces_set), where it slides
 *   only within the pieces past the limit. Gouraud shading moves the same way.
 * - An edge can be one dot apart, the cut's corners being whole dots. Two faces that share a side are cut at the same
 *   dot.
 *
 * What is left of a face is one to three commands, each with a table of light_gst_set's pool when it is lit or has
 * Gouraud shading: both need the room. A mesh's faces past the limit are cut together once the mesh's faces are worked
 * out, which costs the CPU some 55 microseconds a face cut on the emulator (docs/decisions.md, #1124). These go out
 * whole, whatever the limit: lines and polylines; shadow and
 * half-transparency, which would be done twice where two quads meet; a quad with a corner turned in or crossed over
 * itself; and render_fixed_xform's faces with Gouraud shading. A program's own commands (render_cmdt_insert) are never
 * touched.
 *
 * It holds from the next mesh on, for both cameras and both CPUs, so a road can have one limit and what stands on it
 * another. After a change of display mode it works the projection out again, with the DIVU: not from an interrupt handler
 * (cpu/divu.h).
 *
 * @param dots The limit, in dots from the middle of the screen.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t road, car; // the program's own
 * extern fix16_mat43_t world_matrix, car_matrix;
 * render_guard_set(255); // the road's long faces, cut near the screen
 * render_mesh_xform(&road, &world_matrix);
 * render_guard_set(RENDER_GUARD_MAX);
 * render_mesh_xform(&car, &car_matrix);
 * @endcode
 */
extern void render_guard_set(uint32_t dots);
/**
 * Sets the row the clear polygon ends at.
 *
 * The VDP1's erase in the V blank is sure to reach only the first rows of the screen (vdp1_sync_erase_rows_get()), and
 * the rest is painted by a polygon in the erase's colour, the first thing each list draws. At 320x240 on NTSC it goes
 * from row 105 to the bottom, 1.67 ms of the VDP1's time by the emulator's figures. A program whose own faces cover the
 * lower part of the screen, as a floor or a track does, says here from which row on they do, and the polygon ends
 * before it.
 *
 * - By default it is the display's height: the polygon goes to the bottom.
 * - A row the erase already reaches leaves the polygon out. The V blank erases as always, which is what
 *   RENDER_FLAGS_NO_CLEAR doesn't do.
 * - What the program's faces leave open from this row down keeps what an earlier frame drew there: saying it right is the
 *   program's part.
 *
 * It is read by render_end() and render_list_send(), so it is the frame's they end, and it holds for the ones after it
 * until it is set again. Of two lists (render_two_lists_set()) the one being drawn keeps its own. It may be called
 * between render_meshes_post() and render_meshes_wait(). A change of display mode puts it back to the height, and after
 * one it works the projection out again, with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param row The first row the program covers, from 0 at the top, in the display mode's rows, both fields' in
 * double-density interlace. More than the display's height is taken as that.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t floor_mesh; // the program's own: over the screen from row 120 down
 * extern fix16_mat43_t world_matrix;
 * render_mesh_xform(&floor_mesh, &world_matrix);
 * render_clear_end_set(120);
 * render_end();
 * @endcode
 */
extern void render_clear_end_set(uint32_t row);
/**
 * Sets the far plane: the view distance doubled level times. Call it after render_perspective_set.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param level 0 to 3: 1 at 90 degrees on 320 dots is 160 * 2, 320 units. A larger one is taken as 3.
 *
 * ### Example
 * @code{.c}
 * render_far_level_set(1);
 * @endcode
 */
extern void render_far_level_set(uint32_t level);
/**
 * Sets the sort list buffer and its count, used for depth sorting of faces and inserted commands.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param sort_list_buffer The buffer for sort lists; must not be NULL.
 * @param count The number of sort lists; must be a power of two.
 *
 * ### Example
 * @code{.c}
 * static sort_list_t my_sort_lists[256];
 * render_sort_depth_set(my_sort_lists, 256);
 * @endcode
 */
extern void render_sort_depth_set(sort_list_t *sort_list_buffer, uint16_t count);
/**
 * Keeps the frame's command list in two places of VDP1 VRAM, so that render_end sends a list while the VDP1 draws the
 * one before, and the next drawing starts at the change of buffers with no list to copy first (#1142). The command
 * region of vdp1_vram_partitions_set, after the 4 tables of libmic3d's preamble, is cut in two halves: a list holds
 * half of what it held (1022 commands of Janus's default 2048 tables), or CONFIG_MIC3D_CMDT_COUNT less one if fewer,
 * and one command more stops on an assert. Off by default.
 *
 * With it on, the loop calls render_end with the list before still being drawn, with no vdp1_sync_wait before it:
 * meshes, render_end, vdp1_sync_render, vdp1_sync. render_end sends the list to the half the VDP1 isn't reading, then
 * waits for the drawing of the list before to end, at the change of buffers at the latest, and only then writes the
 * command that calls the new one; a program that calls it with a list being drawn and another waiting for the change
 * waits there too. vdp1_sync_render waits for the change and starts the new list. The tables of light_gst_set and the
 * texture copies of render_subdivide_auto_set are written after that wait, when nothing reads them, so they need one
 * place as without it. What the program writes to VRAM by itself (gst_put, lamps, vdp1_sync_cmdt_put) is its own to
 * keep off the list being drawn. A vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT) program calls vdp2_sync for a frame
 * before the next render_end, as without it.
 *
 * It takes a variable or a fixed interval (vdp1_sync_interval_set): render_end stops on an assert in the automatic one,
 * and in double-density interlace, which takes it. Call it between frames, not between a frame's meshes; it waits for
 * the sync of the list before (vdp1_sync_wait) when it changes the setting.
 *
 * @param two_lists True for two places, false for the one that libmic3d starts with.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t mesh;
 * extern const fix16_mat43_t world_matrix;
 * vdp1_sync_interval_set(-1);
 * render_two_lists_set(true);
 *
 * while (true) {
 * 	render_mesh_xform(&mesh, &world_matrix);
 * 	render_end();
 * 	vdp1_sync_render();
 * 	vdp1_sync();
 * }
 * @endcode
 */
extern void render_two_lists_set(bool two_lists);
/**
 * render_end in two parts, the first (#1142): sorts the frame's commands and sends the list to the half of the region the
 * VDP1 isn't reading, and returns with no wait for a drawing or a change. render_list_call names it. Only with
 * render_two_lists_set(true). The next frame's first command waits for this list's transfer.
 *
 * It waits only while the list sent before hasn't been called: without a render_list_call to come, it waits for ever, so
 * a program that sends from its main code and calls from the VBLANK-OUT handler needs that interrupt unmasked. The
 * Gouraud tables of light_gst_set (lit faces, faces cut or turned with shading) and the texture copies of
 * render_subdivide_auto_set have no place in a split frame: it stops on an assert with either. Don't mix it with
 * render_end while a list it sent hasn't been called.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t mesh;
 * extern const fix16_mat43_t world_matrix;
 *
 * while (true) { // render_list_call's example has the VBLANK-OUT handler that calls each list
 * 	render_mesh_xform(&mesh, &world_matrix);
 * 	render_list_send();
 * }
 * @endcode
 */
extern void render_list_send(void);
/**
 * The second part (#1142): writes, with this CPU, the command at table 2 that calls the list last sent, sets that list's
 * change mode, and puts it (vdp1_sync_force_put), so that the next vdp1_sync_render starts it. It does nothing when no
 * list was sent, while the sync of the list before hasn't ended, or while a put of the program's own
 * (vdp1_sync_cmdt_put and its like) hasn't had its transfer's end taken: the list then stays pending, so a program that
 * calls it from two places has to call it again. It waits for nothing but the list's own transfer if that is still
 * going.
 *
 * The master calls it, from the main code, from the VBLANK-OUT handler (vdp_sync_vblank_out_set), which can call it,
 * vdp1_sync_render and vdp1_sync every time, or with the interrupts masked. It never changes the mask (#1209): a V blank
 * that is pending runs its handlers only when the caller brings the mask down. It isn't reentrant: a program that calls
 * it from the main code and from a handler masks the handler out around the main code's call. With the mask at
 * VBLANK-OUT's level (14) or above, a sync that is running doesn't end, so nothing is called until the mask comes down.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d.h>
 *
 * extern const mesh_t mesh;
 * extern const fix16_mat43_t world_matrix;
 *
 * static void vblank_out(void *work) {
 * 	render_list_call();
 * 	vdp1_sync_render();
 * 	vdp1_sync();
 * }
 *
 * void run(void) {
 * 	vdp1_sync_interval_set(-1);
 * 	render_two_lists_set(true);
 * 	vdp_sync_vblank_out_set(vblank_out, NULL);
 *
 * 	while (true) {
 * 		render_mesh_xform(&mesh, &world_matrix);
 * 		render_list_send();
 * 	}
 * }
 * @endcode
 */
extern void render_list_call(void);
/**
 * Finishes the frame: sorts all accumulated commands, sets up the VDP1 subroutine call, and puts the command list to
 * the VDP1.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * ### Example
 * @code{.c}
 * render_end();
 * @endcode
 */
extern void render_end(void);
/** The commands the last render_end gave the VDP1: the meshes' faces it drew
 * (culled ones are not there) and the program's own (render_cmdt_insert), not
 * the clear polygon nor the list's own commands; 0 before the first (#417)
 *
 * @return The number of commands the last render_end gave the VDP1, or 0 before the first.
 *
 * ### Example
 * @code{.c}
 * render_end();
 * uint32_t count = render_cmdt_count_get();
 * @endcode
 */
extern uint32_t render_cmdt_count_get(void);
/** Which tests leave out a whole mesh, by its bounding sphere (mesh_t's
 * bound), before a point of it is transformed (#870): RENDER_CULL_ALL, what
 * mic3d_init leaves, RENDER_CULL_NONE, or RENDER_CULL_* together. The
 * occluders' and the portals' (#702) do nothing until the program gives one
 * (render_occluder_add, render_portal_enter). The frustum's leaves out only meshes
 * none of whose faces would have been drawn, so the frame is the same with it
 * and without it: the sphere wholly before the near plane, past the last sort
 * list, or past one side of the screen, with either camera and in every display
 * mode. A mesh with no sphere (MESH_BOUND_NONE) is always transformed. The
 * world and the camera's matrix can scale: a sphere they stretch is tested
 * stretched, one they shrink at its own size, so it is kept a little longer.
 * The sphere, placed in view space, must fit fix16, as the points must. Set
 * before a mesh, it is that mesh's.
 *
 * The frustum's test costs about 170 cycles a mesh that is seen, and one left
 * out about 450 in all, where its points and faces cost thousands (#698, on
 * chevoz: 0.8 ms of 27 with 120 small meshes all in view, and 7.7 ms where 17.6
 * were with 13 of a scene's 53 in view). It pays unless nearly nothing is ever
 * out: a program whose meshes are always in view takes it off. It is that cheap
 * for a world matrix that doesn't scale, a world within 2048 units of 0 and a
 * mode whose dots aren't halved. The others, and every mesh while there is an
 * occluder or a portal, take the whole test, 800 to 1100 a mesh
 *
 * @param culls The tests to run, RENDER_CULL_* together.
 *
 * ### Example
 * @code{.c}
 * render_cull_set(RENDER_CULL_NONE); // every mesh transformed, to see what the cull saves
 * @endcode
 */
extern void render_cull_set(render_cull_t culls);
/** What the last frame's meshes came to (up to the last render_end): how many
 * render_mesh_xform was given, how many each test left out, and the points
 * transformed (#870)
 *
 * @return The last frame's counts.
 *
 * ### Example
 * @code{.c}
 * render_end();
 * const render_mesh_stats_t *stats = render_mesh_stats_get();
 * uint32_t drawn = stats->meshes - stats->frustum - stats->occluders - stats->portals;
 * @endcode
 */
extern const render_mesh_stats_t *render_mesh_stats_get(void);
/** Says that a flat face hides what is behind it, until render_end (#702): a
 * mesh given after it (render_mesh_xform) whose bounding sphere is wholly behind
 * the face, as the camera sees it, is left out before a point of it is
 * transformed. For a frame's few large faces, a wall or a hillside: each mesh the
 * frustum lets through is tested against each of them. The face is the program's
 * to draw: it must be there, whole and with no hole or transparent dot, or what
 * it hides is missing. A mesh that only touches its outline on the screen, two
 * dots in, is drawn
 *
 * After a change of display mode it works the projection out again, with the DIVU,
 * and it divides with it: not from an interrupt handler (cpu/divu.h).
 *
 * @param corners Its four corners in the world, in order round it, convex; two the same make a triangle.
 * @return Whether it hides: not when a corner is before the near plane or past the last sort list, where a face may
 *         not be drawn, nor when it is seen edge on, nor past CONFIG_MIC3D_OCCLUDERS_COUNT a frame, nor with
 *         RENDER_CULL_OCCLUDERS off.
 *
 * ### Example
 * @code{.c}
 * extern const fix16_vec3_t wall[4]; // a wall the program draws too
 * extern const mesh_t house; // behind it, or not: the camera moves
 * extern fix16_mat43_t house_matrix;
 * render_occluder_add(wall); // the frame's occluders first, once the camera is placed
 * render_mesh_xform(&house, &house_matrix);
 * @endcode
 */
extern bool render_occluder_add(const fix16_vec3_t *corners);
/** Enters a portal, the opening through which a room is seen from another
 * (#702): until its render_portal_leave, a mesh whose bounding sphere is wholly
 * outside the rectangle of the screen the opening takes is left out before a
 * point of it is transformed. A portal entered inside another keeps only what
 * both take. The camera is the same from the portal to its leave
 *
 * Of a mesh that isn't left out, a face wholly outside that rectangle isn't
 * drawn, and one that crosses its sides is drawn inside it alone, by the VDP1's
 * user clipping (#1016): the dots inside are the ones it has whole. What of a
 * room shows between the rectangle and an opening that isn't one on the screen
 * is still for the walls round it to cover, which are nearer. The commands the
 * program inserts (render_cmdt_insert) in the portal are taken like the faces.
 * One left out takes its place in the frame's commands all the same. Each time
 * the sorted list goes from the faces of one rectangle to another's, a command
 * more sets it, so a frame's commands need room for those. The VDP1 keeps one
 * user clipping area, and a frame with a portal leaves its own in it: a program
 * that draws with one sets it again after libmic3d's list, and what has user
 * clipping in its own draw mode is drawn in a portal's. On the native, at 12
 * faces across the sides of a 140 by 100 opening, the clipping took the VDP1 207
 * us more than the same faces already cut, and cutting 12 faces at one plane, of
 * the four there would be, took the SH-2 1394.
 * render_cull_set without RENDER_CULL_PORTAL_FACES draws those faces whole
 *
 * After a change of display mode it works the projection out again, with the DIVU,
 * and it divides with it: not from an interrupt handler (cpu/divu.h).
 *
 * @param corners The opening's four corners in the world; with one before the near plane the camera may be in the
 *                opening, and what the portal outside it takes is taken.
 * @return Whether anything can be seen through it. When false the room can be skipped, and what is drawn in it is left
 *         out, meshes with no sphere too. Either way the portal is entered, and must be left before render_end. With
 *         RENDER_CULL_PORTALS off it takes the whole screen.
 *
 * ### Example
 * @code{.c}
 * extern const fix16_vec3_t doorway[4]; // the program's own
 * extern const mesh_t room;
 * extern fix16_mat43_t room_matrix;
 * if (render_portal_enter(doorway)) {
 *     render_mesh_xform(&room, &room_matrix);
 * }
 * render_portal_leave();
 * @endcode
 */
extern bool render_portal_enter(const fix16_vec3_t *corners);
/** Leaves the portal entered last (render_portal_enter, #702)
 *
 * ### Example
 * @code{.c}
 * render_portal_leave(); // the room is drawn: back to the one it is seen from
 * @endcode
 */
extern void render_portal_leave(void);
/** Works out a mesh's bounding sphere from its points (#870): the centre of the
 * box round them, and the distance to the farthest, rounded up. satasset's meshes
 * have theirs, so it is for a mesh the program makes. It reads every point, so it
 * goes once, when the mesh is made
 *
 * @param mesh The mesh, its points set; its bound is written.
 *
 * ### Example
 * @code{.c}
 * extern mesh_t my_mesh; // the program's own, its points filled in
 * mesh_bound_make(&my_mesh);
 * @endcode
 */
extern void mesh_bound_make(mesh_t *mesh);

/** A sprite that stands in the scene (render_sprites_xform, #1176): a picture that always faces the camera and is as
 * large as its distance makes it. It has one point, whose depth is the whole sprite's, and its four sides are told from
 * that point in the units of the scene, the screen's way: right and down are more, with either camera.
 *
 * The sides are where the picture's first and last dots go, their centres, as every VDP1 command's corners are: a
 * picture of w dots over a width of s units, its middle at the point, has left = -(s - s / w) / 2 and right the same
 * without the sign. A side given in the other's place turns the picture over. */
typedef struct render_sprite {
    /** Where it is, in the space of the world matrix. */
    fix16_vec3_t point;
    /** Its left side, from the point. */
    fix16_t left;
    /** Its top side, from the point. */
    fix16_t top;
    /** Its right side, from the point. */
    fix16_t right;
    /** Its bottom side, from the point. */
    fix16_t bottom;
    /** Its picture: a command of the program's with the draw mode, the colour, the character, its size and the Gouraud
     * table of the one to draw, and whether it is flipped. Nothing else of it is read, and several sprites may give the
     * same one. */
    const vdp1_cmdt_t *cmdt;
} render_sprite_t;

/**
 * Draws sprites that stand in the scene (#1176): each one's point through the camera and the world matrix, as a mesh's,
 * and a scaled sprite command of its size there, sorted at the point's depth. The program works out no point and takes
 * no command. A list of meshes takes them too, for the slave to do (render_mesh_instance_t's sprites).
 *
 * One whose point is before the first sort list, behind the eye among them, or past the last, and one wholly off a side
 * of the screen, is left out. A side past the coordinates the VDP1 takes, -1024 to 1023, is held there. One that is
 * whole on the screen gets CMDPMOD's bit that turns pre-clipping off. In a list of depth the first one given is over
 * the others, and over the faces given after them. Lighting and the depth cue leave them as they are.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param sprites The sprites; may be NULL when count is 0. Neither they nor their commands change while the call runs.
 * @param count How many.
 * @param world_matrix Their points' world transformation matrix, which doesn't turn or scale their sides; must not be
 *        NULL.
 *
 * ### Example
 * @code{.c}
 * extern const vdp1_cmdt_t ring; // the program's own: the picture's mode, colours, character and size, 16 by 16 dots
 * static render_sprite_t rings[8];
 * fix16_mat43_t world;
 * fix16_mat43_identity(&world);
 * for (uint32_t i = 0; i < 8; i++) {
 *     rings[i] = (render_sprite_t){ .point = { .x = FIX16(0.0), .y = FIX16(0.0), .z = fix16_int32_from(-40 - (8 * i)) },
 *         // 2 units across, less half a dot on each side
 *         .left = FIX16(-0.9375), .top = FIX16(-0.9375), .right = FIX16(0.9375), .bottom = FIX16(0.9375),
 *         .cmdt = &ring };
 * }
 * render_sprites_xform(rings, 8, &world);
 * @endcode
 */
extern void render_sprites_xform(const render_sprite_t *sprites, uint32_t count,
  const fix16_mat43_t *world_matrix);

/** One model of a list (render_meshes_xform, #1125, and render_meshes_post, #1140): what to draw and where it is in the
 * world. It is one of five things, by which fields are set (#1156), each drawn as its own call draws it:
 *
 *   mesh                        render_mesh_xform
 *   mesh, fixed                 render_fixed_xform
 *   frames, vectors             render_frame_xform
 *   frames, fixed, vectors      render_frame_fixed_xform
 *   sprites, sprites_count      render_sprites_xform (#1176)
 *
 * The fields a model doesn't use are NULL, as an initializer that names its fields leaves them: a program that fills an
 * instance field by field starts from a zeroed one. An instance with fixed lists needs the camera within their range
 * (mesh_fixed_camera_test), asserted as the calls assert it. */
typedef struct render_mesh_instance {
    /** The still model to draw; NULL with frames. */
    const mesh_t *mesh;
    /** Its world transformation matrix. */
    const fix16_mat43_t *world_matrix;
    /** The model animated by its points (#1047) to draw a frame of, or NULL. */
    const mesh_frames_t *frames;
    /** The lists to draw the model from (#1048), or NULL to draw it as a mesh. */
    const mesh_fixed_t *fixed;
    /** With frames: the program's memory the frame is worked out in, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS).
     * The instances of a list may give the same, as large as the largest of their models needs: each is drawn before the
     * next one's frame is worked out. */
    fix16_vec3_t *vectors;
    /** Which frame, and which list: under the count of frames and of fixed, 0 for a still model. Read with either. */
    uint32_t frame;
    /** Sprites that stand in the scene (#1176), in place of a model, or NULL. */
    const render_sprite_t *sprites;
    /** With sprites: how many. */
    uint32_t sprites_count;
} render_mesh_instance_t;

/**
 * Draws a list of meshes as render_mesh_xform does each in turn: the same commands, sorted into the same lists in the
 * same order. With RENDER_CPUS_SPLIT (render_cpus_set) the slave takes whole meshes while the master does others,
 * instead of half of each: for a scene of many small meshes, where splitting each one costs the master more than it
 * saves. A mesh of over 48 faces or 128 points is split as render_mesh_xform splits it, in its place; with
 * render_subdivide_set or tlist_pieces_set in use, and on one CPU, the list is drawn mesh by mesh. A frame of an animated
 * model, a model drawn from fixed lists and an instance of sprites are drawn by the master in their place, as their own
 * calls draw them. The meshes,
 * frames, lists, matrices and textures aren't changed while the call runs.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param instances The meshes, in the order they are drawn; may be NULL when count is 0.
 * @param count How many.
 *
 * ### Example
 * @code{.c}
 * static render_mesh_instance_t road[2];
 * extern mesh_t segment; // the program's own, loaded before
 * static fix16_mat43_t worlds[2];
 * road[0] = (render_mesh_instance_t){ .mesh = &segment, .world_matrix = &worlds[0] };
 * road[1] = (render_mesh_instance_t){ .mesh = &segment, .world_matrix = &worlds[1] };
 * render_cpus_set(RENDER_CPUS_SPLIT);
 * render_meshes_xform(road, 2);
 * @endcode
 */
extern void render_meshes_xform(const render_mesh_instance_t *instances, uint32_t count);

/**
 * Hands a list of meshes to the slave SH-2 and returns at once (#1140): the slave draws it alone, as render_meshes_xform
 * does on one CPU, the same commands sorted into the same lists in the same order, while the program goes on with its
 * own work. render_meshes_wait ends it, and then render_cmdt_insert and render_end as always. For a program whose own
 * logic fills the master.
 *
 * Between the two:
 * - The program calls nothing of libmic3d: the slave owns its state. A call stops on an assert that names it. But
 *   mic3d/model_draw.h's, which read and write none of that state.
 * - What the list is drawn from stays as it was: the instances, their meshes, frames, lists, matrices and sprites, with
 *   the sprites' commands, the textures,
 *   the camera (camera_matrix_get's matrix too) and the display mode. A program that moves its meshes meanwhile keeps two
 *   sets of matrices and posts one while it writes the other.
 * - The vectors' memory of its instances of animated models is the slave's: the program neither reads nor writes it, and
 *   what it holds after the wait is no frame the program can count on.
 * - The program's own jobs (cpu/job.h) share the slave: one posted before runs before the list, and the list's end
 *   waits for one that runs.
 *
 * With RENDER_CPUS_MASTER (render_cpus_set) the post draws the list itself, on the master, and the wait has nothing to
 * wait for: the same program on one CPU. With RENDER_CPUS_SPLIT the slave must be one of the job system's workers
 * (cpu_jobs_workers_set).
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param instances The meshes, in the order they are drawn; may be NULL when count is 0.
 * @param count How many.
 *
 * ### Example
 * @code{.c}
 * static render_mesh_instance_t road[2];
 * extern void logic_run(void); // the program's own, which doesn't move what road draws
 * render_cpus_set(RENDER_CPUS_SPLIT);
 * render_meshes_post(road, 2);
 * logic_run();
 * render_meshes_wait();
 * render_end();
 * @endcode
 *
 * With an animated model drawn from its lists, and the ground under it:
 * @code{.c}
 * static render_mesh_instance_t scene[2];
 * extern const mesh_t ground;       // satasset's
 * extern const mesh_frames_t runner; // satasset's, with VIEW and FIXED
 * extern const mesh_fixed_t runner_fixed;
 * extern fix16_mat43_t ground_world, runner_world; // the program's own
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 0)]; // or RUNNER_VECTORS
 * static uint32_t frame;
 * scene[0] = (render_mesh_instance_t){ .mesh = &ground, .world_matrix = &ground_world };
 * scene[1] = (render_mesh_instance_t){ .frames = &runner, .fixed = &runner_fixed, .frame = frame,
 *     .vectors = vectors, .world_matrix = &runner_world };
 * render_meshes_post(scene, 2);
 * render_meshes_wait();
 * render_end();
 * @endcode
 */
extern void render_meshes_post(const render_mesh_instance_t *instances, uint32_t count);
/**
 * Ends the list render_meshes_post gave the slave (#1140), after which libmic3d is the program's again. Only after a
 * render_meshes_post, once.
 *
 * A master that gets here before the slave has ended takes the list's last meshes and works them out itself while the
 * slave draws the others (#1158), so what is left is shared and not waited for. The frame is the one the slave alone
 * makes: the same faces in the same order. Only with memory given by render_meshes_memory_set, and then it takes
 * meshes among the list's last 64, up to 128 points each, as many as its records hold; none with render_subdivide_set
 * or tlist_pieces_set in use.
 * It stops at an instance with frames, fixed lists or sprites, which is the slave's, so those go first in a list where
 * there is a choice. A plain mesh after one of those may not have its points in that instance's vectors, which the slave can be
 * writing while the master reads the mesh.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * ### Example
 * @code{.c}
 * render_meshes_wait();
 * render_end();
 * @endcode
 */
extern void render_meshes_wait(void);

/** The bytes of a record of render_meshes_memory_set's memory: a command of a mesh the master takes. */
#define RENDER_MESHES_RECORD_SIZE	48
/** The bytes of that memory besides its records. */
#define RENDER_MESHES_MEMORY_FIXED	3072
/** The bytes to give render_meshes_memory_set for a count of records. */
#define RENDER_MESHES_MEMORY_SIZE(records)	(RENDER_MESHES_MEMORY_FIXED + ((records) * RENDER_MESHES_RECORD_SIZE))

/**
 * Gives render_meshes_wait the memory it takes a posted list's last meshes with (#1158). With none, the wait waits for
 * the slave to do the whole list, and the program pays no memory. A mesh taken needs a record a face and 8 more, so the
 * records are those of the meshes the master may get to: more are not used, and a mesh that no longer fits is left to
 * the slave, with those before it.
 *
 * The memory is libmic3d's from each render_meshes_post to its render_meshes_wait; out of those it is the program's,
 * whose contents don't matter. It stays given until another call: a program that has it only for a while takes it back
 * with NULL.
 *
 * @param memory The memory, of RENDER_MESHES_MEMORY_SIZE(records) bytes, with any alignment; NULL for none.
 * @param size Its bytes. Under RENDER_MESHES_MEMORY_SIZE(1) it is as none.
 *
 * ### Example
 * @code{.c}
 * static uint8_t taken[RENDER_MESHES_MEMORY_SIZE(256)];
 * render_meshes_memory_set(taken, sizeof(taken));
 * @endcode
 */
extern void render_meshes_memory_set(void *memory, uint32_t size);

/**
 * Transforms a mesh's vertices through the camera and world matrix, culls faces, and accumulates their VDP1 commands
 * for the frame. A mesh whose bounding sphere is out of view is left out before any of it (render_cull_set).
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param mesh The mesh to draw; must not be NULL.
 * @param world_matrix The mesh's world transformation matrix; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern mesh_t my_mesh; // the program's own, loaded before
 * extern fix16_mat43_t world_matrix; // the program's own
 * render_mesh_xform(&my_mesh, &world_matrix);
 * @endcode
 */
extern void render_mesh_xform(const mesh_t *mesh,
  const fix16_mat43_t *world_matrix);
/** Picks the mesh a model of several levels of detail is drawn with (#705), by
 * how many dots it is across on the screen: those of its finest level's sphere
 * (mesh_t's bound, satasset's or mesh_bound_make's), as large as world_matrix
 * makes it, at its centre's distance, in dots of the display mode's finer way,
 * so 640 dots across keep a level twice as far as 320. A level is left for the
 * next when the model is under its dots, and taken back when it is over them by
 * the margin. A sphere whose centre is level with the eye or behind it is the
 * finest. render_levels_xform picks and draws; this is for a program that does
 * something else with the mesh too
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param levels The model's levels, the finest first; the finest's mesh must have a sphere.
 * @param world_matrix The model's world transformation matrix.
 * @param level What the last call picked for this model, updated: one variable for each model on the scene, 0 to
 *              start with. NULL picks with no margin.
 * @return The mesh, or NULL when the model is under its last level's dots.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_levels_t tree; // the program's own levels
 * extern fix16_mat43_t world_matrix; // the program's own
 * static uint8_t tree_level;
 * const mesh_t *mesh = render_levels_pick(&tree, &world_matrix, &tree_level);
 * @endcode
 */
extern const mesh_t *render_levels_pick(const mesh_levels_t *levels,
  const fix16_mat43_t *world_matrix, uint8_t *level);
/** Transforms and draws the level of detail a model takes at its distance
 * (render_levels_pick), or nothing under its last level's dots (#705). The
 * levels are meshes of the program's, in the same axes: satasset's of two or
 * three versions of a model, or the ones it makes of one (LEVEL_FACES, #1015),
 * which come in a mesh_levels_t
 *
 * @param levels The model's levels, the finest first; the finest's mesh must have a sphere.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 * @param level What the last call picked for this model, updated, or NULL for no margin.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t tree_near, tree_middle, tree_far; // satasset's meshes
 * extern fix16_mat43_t world_matrix; // the program's own
 * // The full tree down to 64 dots across, the middle one down to 20, the far one below, and an eighth of margin
 * static const mesh_level_t levels[] = {{&tree_near, 64}, {&tree_middle, 20}, {&tree_far, 0}};
 * static const mesh_levels_t tree = {.levels = levels, .count = 3, .margin = 32};
 * static uint8_t tree_level;
 * render_levels_xform(&tree, &world_matrix, &tree_level);
 * @endcode
 */
extern void render_levels_xform(const mesh_levels_t *levels,
  const fix16_mat43_t *world_matrix, uint8_t *level);
/** Works out a frame of a model animated by its points (#1047) as a mesh of the
 * program's: its points, and the normals the model has, in vectors, and mesh
 * over them, with the frame's sphere. For a program that draws the same frame
 * more than once, or does more with it: render_frame_xform works one out and
 * draws it.
 *
 * @param frames The model; must not be NULL.
 * @param frame Which frame, under its count.
 * @param vectors The program's memory, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS): mesh's as long as mesh is used.
 * @param mesh What render_mesh_xform takes; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_frames_t walker; // satasset's
 * extern fix16_mat43_t left_matrix, right_matrix; // the program's own
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 120)]; // or WALKER_VECTORS
 * mesh_t mesh;
 * mesh_frame_make(&walker, 3, vectors, &mesh);
 * render_mesh_xform(&mesh, &left_matrix);
 * render_mesh_xform(&mesh, &right_matrix);
 * @endcode
 */
extern void mesh_frame_make(const mesh_frames_t *frames, uint32_t frame,
  fix16_vec3_t *vectors, mesh_t *mesh);
/** Works out a model between two of its frames (#1047), as mesh_frame_make does
 * a frame: each point part of the way along the line from where the first has it
 * to where the second does, and each normal the same way, so a normal between
 * two that are an angle apart is shorter than one and its light is less, by the
 * cosine of half the angle in the middle: 0.4 % at 10 degrees, 13 % at 60.
 *
 * @param frames The model; must not be NULL.
 * @param from The first frame, under its count.
 * @param to The second, under its count: from + 1, or 0 after the last one of a loop.
 * @param part How far from from to to, FIX16(0.0) to FIX16(1.0).
 * @param vectors The program's memory, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS): mesh's as long as mesh is used.
 * @param mesh What render_mesh_xform takes; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_frames_t walker; // satasset's
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 120)]; // or WALKER_VECTORS
 * mesh_t mesh;
 * // A quarter of the way from the fourth frame to the fifth
 * mesh_between_make(&walker, 3, 4, FIX16(0.25), vectors, &mesh);
 * @endcode
 */
extern void mesh_between_make(const mesh_frames_t *frames, uint32_t from,
  uint32_t to, fix16_t part, fix16_vec3_t *vectors, mesh_t *mesh);
/** Transforms and draws a frame of a model animated by its points (#1047), as
 * render_mesh_xform does a mesh: the same faces, light and commands as the
 * frame's own model converted by itself. A frame whose sphere is out of view is
 * left out before its points are worked out, and of the normals only the ones
 * the render flags on read are.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param frames The model; must not be NULL.
 * @param frame Which frame, under its count.
 * @param vectors The program's memory, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS): free again when the call returns, so
 * every animated model of a scene can use the same.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_frames_t walker; // satasset's
 * extern fix16_mat43_t world_matrix; // the program's own
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 120)]; // or WALKER_VECTORS
 * static uint32_t frame;
 * render_frame_xform(&walker, frame, vectors, &world_matrix);
 * frame = ((frame + 1) == walker.count) ? 0 : (frame + 1);
 * @endcode
 */
extern void render_frame_xform(const mesh_frames_t *frames, uint32_t frame,
  fix16_vec3_t *vectors, const fix16_mat43_t *world_matrix);
/** Whether the camera is where a model's lists were made for (#1048): its place
 * in the model's own axes, by the world matrix, within mesh_fixed_t's range.
 * render_fixed_xform and render_frame_fixed_xform assert it, in a Janus built
 * to debug. The world matrix turns and moves the model and doesn't scale it.
 *
 * @param fixed The lists; must not be NULL.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 * @return True when the lists are right from there.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t runner; // satasset's
 * extern const mesh_fixed_t runner_fixed;
 * extern fix16_mat43_t world_matrix; // the program's own
 * if (mesh_fixed_camera_test(&runner_fixed, &world_matrix)) {
 *     render_fixed_xform(&runner, &runner_fixed, 0, &world_matrix);
 * } else {
 *     render_mesh_xform(&runner, &world_matrix);
 * }
 * @endcode
 */
extern bool mesh_fixed_camera_test(const mesh_fixed_t *fixed,
  const fix16_mat43_t *world_matrix);
/** Draws a model from its lists (#1048): its points go to the screen, and the
 * faces of the list to the VDP1 as it has them, with no test of which way they
 * look, no sort and no light. All of them take the place in the frame's order
 * of the model's middle, its sphere's centre, so another mesh is wholly before
 * them or wholly behind. The model is whole in front of the near plane: a face
 * with a corner before it isn't drawn. The render flags are not read.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param mesh The model, whole or a frame of mesh_frame_make's; must not be NULL.
 * @param fixed Its lists; must not be NULL.
 * @param frame Which list, under their count: 0 for a still model.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t cockpit; // satasset's, with VIEW and FIXED
 * extern const mesh_fixed_t cockpit_fixed;
 * extern fix16_mat43_t world_matrix; // the program's own
 * render_fixed_xform(&cockpit, &cockpit_fixed, 0, &world_matrix);
 * @endcode
 */
extern void render_fixed_xform(const mesh_t *mesh, const mesh_fixed_t *fixed,
  uint32_t frame, const fix16_mat43_t *world_matrix);
/** Works out the points of a frame of a model animated by its points, and draws
 * it from its list (#1048), as render_fixed_xform does. A frame whose sphere is
 * out of view is left out before its points are worked out. The normals aren't
 * read: a model only drawn this way needs none (FRAME_NORMALS none).
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param frames The model; must not be NULL.
 * @param fixed Its lists, one a frame; must not be NULL.
 * @param frame Which frame, under its count.
 * @param vectors The program's memory, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS): free again when the call returns.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_frames_t runner; // satasset's, with VIEW and FIXED
 * extern const mesh_fixed_t runner_fixed;
 * extern fix16_mat43_t world_matrix; // the program's own
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 0)]; // or RUNNER_VECTORS
 * static uint32_t frame;
 * render_frame_fixed_xform(&runner, &runner_fixed, frame, vectors, &world_matrix);
 * frame = ((frame + 1) == runner.count) ? 0 : (frame + 1);
 * @endcode
 */
extern void render_frame_fixed_xform(const mesh_frames_t *frames,
  const mesh_fixed_t *fixed, uint32_t frame, fix16_vec3_t *vectors,
  const fix16_mat43_t *world_matrix);
/** Transforms and draws a model between two of its frames (#1047): each point
 * part of the way from one to the other (mesh_between_make), so an animation of
 * few frames moves on every picture. With part 0 it is render_frame_xform's
 * frame.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param frames The model; must not be NULL.
 * @param from The first frame, under its count.
 * @param to The second, under its count: from + 1, or 0 after the last one of a loop.
 * @param part How far from from to to, FIX16(0.0) to FIX16(1.0).
 * @param vectors The program's memory, `<SYMBOL>_VECTORS` of it (MESH_FRAMES_VECTORS): free again when the call returns.
 * @param world_matrix The model's world transformation matrix; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_frames_t walker; // satasset's
 * extern fix16_mat43_t world_matrix; // the program's own
 * static fix16_vec3_t vectors[MESH_FRAMES_VECTORS(100, 120)]; // or WALKER_VECTORS
 * static uint32_t ticks; // of a sixtieth: six a frame of the animation
 * const uint32_t from = (ticks / 6) % walker.count;
 * const uint32_t to = ((from + 1) == walker.count) ? 0 : (from + 1);
 * render_between_xform(&walker, from, to, (fix16_t)(((ticks % 6) << 16) / 6), vectors, &world_matrix);
 * ticks++;
 * @endcode
 */
extern void render_between_xform(const mesh_frames_t *frames, uint32_t from,
  uint32_t to, fix16_t part, fix16_vec3_t *vectors,
  const fix16_mat43_t *world_matrix);
/** A copy of cmdt goes in the sort at depth_z, a view-space z (negative in
 * front), unless all it draws is past one side of the screen: worked out from
 * the words its command reads, its four vertices, a normal sprite's A and
 * size, a scaled sprite's two vertices or zoom point and display width, a
 * line's two ends, and no other (#335). A command with four vertices (a
 * distorted sprite, a polygon, a polyline) whose vertex A is off the screen is
 * turned in the copy so that A is on it, the other commands never are; with
 * Gouraud shading on the turned copy points at a table of
 * light_gst_set's pool with cmdt's entries turned the same way (#312), so a
 * program that inserts Gouraud commands sets that pool, lit or not. cmdt and
 * its own table are never changed
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param cmdt The command to insert; must not be NULL.
 * @param depth_z The depth for sorting, a view-space z (negative in front).
 *
 * ### Example
 * @code{.c}
 * extern const vdp1_cmdt_t marker; // the program's own command: a sprite over the scene
 * render_cmdt_insert(&marker, FIX16(-100.0));
 * @endcode
 */
extern void render_cmdt_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z);
/**
 * Inserts a VDP1 command into the frame's sort without checking screen bounds; commands at or above
 * VDP1_CMDT_USER_CLIP_COORD are still rejected.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param cmdt The command to insert; must not be NULL.
 * @param depth_z The depth for sorting, a view-space z (negative in front).
 *
 * ### Example
 * @code{.c}
 * extern const vdp1_cmdt_t my_cmdt; // the program's own command
 * render_cmdt_nocheck_insert(&my_cmdt, FIX16(-100.0));
 * @endcode
 */
extern void render_cmdt_nocheck_insert(const vdp1_cmdt_t *cmdt,
  fix16_t depth_z);
/**
 * Takes count command tables of the frame's pool, one after another, for the program to write, linked to be drawn from
 * the first to the last in depth_z's sort list: a figure or a HUD at one depth, with no copy (#1145).
 *
 * The order within a sort list is this, of a run and of every command and face: what is inserted later is drawn first.
 * So a run is drawn over what goes in its list after it and under what was there before. A HUD is a run at the near
 * depth taken before the meshes, over every face of the nearest list, where those cut at the near plane are; a
 * background is a run at the farthest depth taken after them.
 *
 * The program writes every one of the count tables whole, each a command that draws (under VDP1_CMDT_USER_CLIP_COORD),
 * before render_end; nothing is culled or turned. render_end writes over CMDCTRL's bits 15 to 12 (END and the jump
 * mode) and over CMDLINK. In a portal's window a table is cut as an inserted command is: left out when wholly outside
 * it, and one that crosses its sides gets CMDPMOD's user clipping bits, with pre-clipping on.
 *
 * The tables count in render_cmdt_count_get and against the same limit as every command. As with the rest,
 * render_sort_depth_set must have been called.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param count How many tables.
 * @param depth_z The depth for sorting, a view-space z (negative in front).
 * @return The first table, or NULL when count is 0 or depth_z is out of the sort lists, as render_cmdt_nocheck_insert
 * leaves such a command out.
 *
 * ### Example
 * @code{.c}
 * vdp1_cmdt_t * const hud = render_cmdts_take(2, FIX16(-1.0));
 * if (hud != NULL) {
 *     extern const vdp1_cmdt_t panel; // the program's own
 *     hud[0] = panel;
 *     hud[1] = panel;
 * }
 * @endcode
 */
extern vdp1_cmdt_t *render_cmdts_take(uint32_t count, fix16_t depth_z);
/**
 * As render_cmdts_take for one table at each of several depths (#1176): the same tables in the same order as a call for
 * each, for less than what the calls cost. What render_cmdts_take says of the tables holds for these.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param depths The depth of each, a view-space z (negative in front); may be NULL when count is 0.
 * @param count How many.
 * @param cmdts Where each one's table is written, or NULL for one whose depth is out of the sort lists; may be NULL when
 * count is 0. Those that aren't NULL are one after another in memory.
 * @return How many tables there are.
 *
 * ### Example
 * @code{.c}
 * static const fix16_t depths[2] = { FIX16(-40.0), FIX16(-90.0) };
 * extern const vdp1_cmdt_t marks[2]; // the program's own
 * vdp1_cmdt_t *cmdts[2];
 * (void)render_cmdts_depths_take(depths, 2, cmdts);
 * for (uint32_t i = 0; i < 2; i++) {
 *     if (cmdts[i] != NULL) {
 *         *cmdts[i] = marks[i];
 *     }
 * }
 * @endcode
 */
extern uint32_t render_cmdts_depths_take(const fix16_t *depths, uint32_t count,
  vdp1_cmdt_t **cmdts);
/**
 * As render_cmdts_take, with the tables copied from the program's array, in its order (#1145). Commands at or above
 * VDP1_CMDT_USER_CLIP_COORD are left out, as render_cmdt_nocheck_insert leaves them; nothing is culled or turned.
 *
 * After a change of display mode it works the projection out again, with the DIVU:
 * not from an interrupt handler (cpu/divu.h).
 *
 * @param cmdts The commands; must not be NULL. The array is never changed, and can change once it returns.
 * @param count How many commands.
 * @param depth_z The depth for sorting, a view-space z (negative in front).
 *
 * ### Example
 * @code{.c}
 * static vdp1_cmdt_t figure[160]; // the program's own polygons, from the back one to the front one
 * render_cmdts_insert(figure, 160, FIX16(-100.0));
 * @endcode
 */
extern void render_cmdts_insert(const vdp1_cmdt_t *cmdts, uint32_t count,
  fix16_t depth_z);
/** A program's point projected as a mesh's point is (#396): with either camera
 * its screen point is the vertex a mesh with that point and that world matrix
 * would have, y included, so a command placed on it lands on the mesh; past
 * int16_t's range it is held at the end it is past, as a mesh's is (#142).
 * depth_value is the perspective's screen distance over z, or the
 * orthographic camera's z
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param world_matrix The mesh's world transformation matrix; must not be NULL.
 * @param point The world-space point to project; must not be NULL.
 * @param xform The output screen-space result; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * fix16_mat43_t world;
 * fix16_mat43_identity(&world);
 * const fix16_vec3_t tip = FIX16_VEC3_INITIALIZER(0.0, 2.0, 0.0);
 * xform_t xform;
 * render_point_xform(&world, &tip, &xform);
 * // xform's screen point is where the mesh's point at tip would be drawn
 * @endcode
 */
extern void render_point_xform(const fix16_mat43_t *world_matrix,
  const fix16_vec3_t *point, xform_t *xform);
/**
 * Projects an array of world-space points through the camera and world matrix into screen-space xform_t values.
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param world_matrix The world transformation matrix; must not be NULL.
 * @param points The array of world-space points; must not be NULL.
 * @param xforms The output array of transformed points; must not be NULL.
 * @param count The number of points to transform.
 *
 * ### Example
 * @code{.c}
 * extern const fix16_vec3_t points[8]; // the program's own
 * fix16_mat43_t world_matrix;
 * fix16_mat43_identity(&world_matrix);
 * xform_t xforms[8];
 * render_points_xform(&world_matrix, points, xforms, 8);
 * @endcode
 */
extern void render_points_xform(const fix16_mat43_t *world_matrix,
  const fix16_vec3_t *points, xform_t *xforms, uint32_t count);

/** Draws each textured face that has a corner less than distance in front of
 * the eye, and whose texture has pieces (tlist_pieces_set), as that many
 * faces, each with its own piece of the character (#147): the VDP1 maps a
 * character onto a quad with no perspective, which near the eye is far from
 * right, and less so on each piece. Every piece is a face of its own from the
 * near plane on (its cuts, its culls, its sort), and with lighting or Gouraud
 * shading takes a table of light_gst_set's pool. RENDER_SUBDIVIDE_NEVER, the
 * default, draws every face whole and RENDER_SUBDIVIDE_ALWAYS none that has
 * pieces; set before a mesh, it is that mesh's. The orthographic camera has no
 * perspective to gain from it. mic3d/subdivide_auto.h has libmic3d pick the
 * pieces of the textures that have none, by how far each face's would slide */
#define RENDER_SUBDIVIDE_NEVER  ((fix16_t)INT32_C(0))
/** Subdivides every textured face that has pieces, regardless of distance. */
#define RENDER_SUBDIVIDE_ALWAYS ((fix16_t)INT32_MAX)
/**
 * Sets the distance threshold for subdividing textured faces into pieces.
 *
 * @param distance The distance in front of the eye; RENDER_SUBDIVIDE_NEVER (0) disables subdivision,
 * RENDER_SUBDIVIDE_ALWAYS subdivides all.
 *
 * ### Example
 * @code{.c}
 * render_subdivide_set(FIX16(50.0));
 * @endcode
 */
extern void render_subdivide_set(fix16_t distance);

/**
 * Sets the texture list and leaves it with no pieces
 *
 * @param textures The texture list to set; NULL clears the count.
 * @param count The number of textures in the list.
 *
 * ### Example
 * @code{.c}
 * vdp1_vram_partitions_t partitions;
 * vdp1_vram_partitions_get(&partitions);
 * // two 32 by 32 characters of 8 bits a dot, at the texture partition's start
 * static texture_t textures[2];
 * for (uint32_t t = 0; t < 2; t++) {
 * 	textures[t].vram_index = TEXTURE_VRAM_INDEX((uintptr_t)partitions.texture_base + (t * 32 * 32));
 * 	textures[t].size = TEXTURE_SIZE(32, 32);
 * }
 * tlist_set(textures, 2);
 * @endcode
 */
extern void tlist_set(const texture_t *textures, uint16_t count);
/**
 * Returns the texture list pointer set by tlist_set.
 *
 * @return The texture list pointer.
 *
 * ### Example
 * @code{.c}
 * const texture_t *textures = tlist_get();
 * @endcode
 */
extern const texture_t *tlist_get(void);
/** Gives a mesh of satasset's its places in VDP1 VRAM and colour RAM (#704), when
 * some of its textures are of 16 or 256 colours: the textures and the CMDCOLR
 * of the faces with a lookup table, which count from the start of
 * `<symbol>_characters`, count from where the program copied it, and the CMDCOLR
 * of those with a colour bank is the bank's. Once for each copy, as it adds. A
 * mesh of RGB characters alone needs only its textures' vram_index moved, and
 * its attributes are const
 *
 * @param textures `<symbol>_textures`.
 * @param textures_count `<SYMBOL>_TEXTURES`.
 * @param attributes `<symbol>_attributes`; the faces with no texture and those of the RGB mode stay as they are.
 * @param attributes_count `<SYMBOL>_POLYGONS`.
 * @param vram_base Where `<symbol>_characters` is in VDP1 VRAM; on a 20H-byte boundary.
 * @param color_bank The CMDCOLR of the colour bank `<symbol>_palette` is in, for the VDP2's sprite type and place in
 * colour RAM the program uses: its low 8 bits are 0. 0 when the mesh has no palette.
 *
 * ### Example
 * @code{.c}
 * extern texture_t house_textures[4]; // satasset's
 * extern attribute_t house_attributes[24];
 * tlist_mesh_place(house_textures, 4, house_attributes, 24, VDP1_VRAM(0x40000), 0);
 * tlist_set(house_textures, 4);
 * @endcode
 */
extern void tlist_mesh_place(texture_t *textures, uint32_t textures_count,
  attribute_t *attributes, uint32_t attributes_count, vdp1_vram_t vram_base,
  uint16_t color_bank);
/** Gives a group of a mesh's baked lamps its level (#1010): the light of the
 * lamps that name the group in satasset's --lamps file, on every face that
 * follows it. The words written are `<SYMBOL>_LAMPS_<GROUP>_WORDS`, 16 a table,
 * at every call: a number fixed when the mesh is made, however many the faces.
 *
 * LAMP_LEVEL_MAX is the mesh as it was baked, every lamp lit. The baked light
 * of a corner is the sum of its lamps kept to 1, and the group's part of it is
 * what that sum loses without the group: 0 leaves the light of the other lamps,
 * and a corner they light to 1 by themselves doesn't change. A level between
 * the two goes straight from one light to the other. Each colour c of a table
 * is written as c (1 - light / 31 (1 - level / LAMP_LEVEL_MAX)), to the nearest
 * step; tools/asset/model.c says what a face is off by. Each group has tables
 * of its own, so the order of the calls doesn't matter.
 *
 * It writes at once, by the CPU, so it is called when the VDP1 isn't drawing:
 * a face drawn while its table is written has some dots of each level. With a
 * variable or a fixed interval (vdp1_sync_interval_set) that is between
 * vdp1_sync_wait(), which returns when the frame buffers have changed and the
 * last list is over, and the next vdp1_sync_render(), which starts the next:
 * before the frame's first render_mesh_xform is a good place. In the automatic
 * interval, double-density interlace's, the VDP1 draws the list again every
 * field, so vdp1_sync_draw_wait() goes just before it: it returns when this
 * field's drawing is over
 *
 * @param tables `<symbol>_lamps_<group>`.
 * @param count `<SYMBOL>_LAMPS_<GROUP>_TABLES`.
 * @param vram_base Where `<symbol>_characters` is in VDP1 VRAM, what tlist_mesh_place was given.
 * @param level 0, the group's lamps off, to LAMP_LEVEL_MAX, lit as baked.
 *
 * ### Example
 * @code{.c}
 * extern const lamp_table_t house_lamps_torch[8]; // satasset's
 * extern uint32_t flicker; // 0 to LAMP_LEVEL_MAX
 * vdp1_sync_wait();
 * lamp_group_set(house_lamps_torch, 8, VDP1_VRAM(0x40000), flicker);
 * @endcode
 */
extern void lamp_group_set(const lamp_table_t *tables, uint32_t count,
  vdp1_vram_t vram_base, uint32_t level);
/** The pieces of the texture list's textures, by texture slot (#147): those of
 * a slot past count, or of any with NULL, are none
 *
 * @param pieces The texture pieces to set; NULL clears the count.
 * @param count The number of texture piece entries.
 *
 * ### Example
 * @code{.c}
 * static texture_pieces_t pieces[2]; // filled by tlist_pieces_make, one per texture slot
 * tlist_pieces_set(pieces, 2);
 * @endcode
 */
extern void tlist_pieces_set(const texture_pieces_t *pieces, uint16_t count);
/** Makes the pieces of a texture whose character, of color_mode, is already in
 * VDP1 VRAM. One column takes no more VRAM, since each piece is some of the
 * character's own rows. With more columns the character is copied to vram_base
 * column by column, as many bytes as it has, and the whole one stays where it
 * is. columns and rows divide the character into pieces of whole dots, each a
 * multiple of 8 dots wide and of 32 bytes in all, or it stops on an assert. A
 * character with end codes can't be cut in columns: each piece starts counting
 * them again. Returns the bytes used from vram_base
 *
 * @param pieces The output piece descriptor; must not be NULL.
 * @param texture The texture whose character to cut into pieces; must not be NULL.
 * @param color_mode The character's colour mode, used to compute piece pitch.
 * @param columns The number of columns to divide the character into.
 * @param rows The number of rows to divide the character into; at most UINT8_MAX.
 * @param vram_base The VRAM address to copy columns to when there is more than one column.
 * @return The bytes used from vram_base, or 0 when there is one column.
 *
 * ### Example
 * @code{.c}
 * extern const texture_t wall; // its character in VDP1 VRAM, 8 bits a dot
 * extern vdp1_vram_t free_vram; // where the program has room for the columns' copies
 * static texture_pieces_t pieces;
 * free_vram += tlist_pieces_make(&pieces, &wall, VDP1_CMDT_CM_CB_256, 2, 4, free_vram);
 * @endcode
 */
extern uint32_t tlist_pieces_make(texture_pieces_t *pieces,
  const texture_t *texture, vdp1_cmdt_cm_t color_mode, uint32_t columns,
  uint32_t rows, vdp1_vram_t vram_base);

/**
 * Sets the Gouraud shading table pool for lighting, with its count and VRAM base address.
 *
 * @param gouraud_tables The array of Gouraud tables.
 * @param count The number of tables in the pool.
 * @param vram_base The VRAM address where the tables are placed.
 *
 * ### Example
 * @code{.c}
 * static vdp1_gouraud_table_t my_gst_pool[4];
 * light_gst_set(my_gst_pool, 4, VDP1_VRAM(0x70000));
 * @endcode
 */
extern void light_gst_set(vdp1_gouraud_table_t *gouraud_tables, uint32_t count,
  vdp1_vram_t vram_base);
/**
 * Sets the direction light id travels, in world space: a vertex whose normal, turned by its world matrix, points
 * against it is lit fully, one at a right angle or turned away is not lit by it. The vector is stored as given and is
 * not normalized here.
 *
 * @param id The light's index; must be less than LIGHT_COUNT.
 * @param dir The direction vector; must not be NULL.
 *
 * ### Example
 * @code{.c}
 * fix16_vec3_t dir = FIX16_VEC3_INITIALIZER(1.0, -1.0, 0.0); light_dir_set(0, &dir);
 * @endcode
 */
extern void light_dir_set(light_id_t id, const fix16_vec3_t *dir);
/**
 * Sets the colour of a light, with each channel in the range 0 to 31.
 *
 * @param id The light's index; must be less than LIGHT_COUNT.
 * @param color The light's RGB colour.
 *
 * ### Example
 * @code{.c}
 * rgb1555_t white = {31, 31, 31}; light_color_set(0, white);
 * @endcode
 */
extern void light_color_set(light_id_t id, rgb1555_t color);
/**
 * Turns a light on or off; an off light keeps its direction and colour.
 *
 * @param id The light's index; must be less than LIGHT_COUNT.
 * @param enabled True to turn the light on, false to turn it off.
 *
 * ### Example
 * @code{.c}
 * light_toggle(0, true);
 * @endcode
 */
extern void light_toggle(light_id_t id, bool enabled);

/* Point lights (#958): lights with a place and a reach, for the few that move
 * or change. A light that stands still is satasset's to bake (LAMPS), and one
 * that only flickers a group of lamps' (lamp_group_set), for less.
 *
 * What a corner of a face gets of a light is what satasset's lamps give:
 *
 *   w = cos a (1 - (d / reach)^2)^2
 *
 * d how far the light is and a the angle between the corner's normal and the
 * way to it, 0 from a right angle on: the point's normal (mesh_t normals), or
 * the face's (polygon_normals) in a mesh with none, which every satasset mesh
 * has. Nothing stands in its way: it casts no shadow. The corner's entry in the
 * face's Gouraud table is then, a channel,
 *
 *   entry = base + colour_1 w_1 + colour_2 w_2 + ...      kept to 31
 *
 * and the VDP1 adds the entry less 16 to each dot (VDP1 User's Manual
 * ST-013-R3, Table 5.3, page 64). So a light adds its own colour, as
 * light_dir_set's do, whatever the face's is. base is
 *   the entry the mesh has, for a face with a table: satasset's baked light;
 *   16, which changes nothing, for one without;
 *   or what the directional lights give the corner (light_mesh_base_lights_set).
 * An entry is within one level of that sum in each channel with up to three
 * lights and three with eight, but for a corner nearer to one than a 128th of a
 * unit.
 *
 * Which faces take it. The VDP1 calculates colour on RGB words alone (page 93):
 *   RGB characters, characters of 16 colours with satasset's lookup tables,
 *       and untextured faces with an RGB code are lit;
 *   a mesh with baked light is lit over it, and one with lamps that change too:
 *       lamp_group_set writes the lookup tables and a point light the Gouraud
 *       ones, so each does its own and neither undoes the other;
 *   a face of 256 colours, or any whose dots are palette numbers, can't be, and
 *       light_mesh_init stops on an assert;
 *   RENDER_FLAGS_FLAT_LIGHTING stays: it is the colour the entry is added to;
 *   RENDER_FLAGS_LIGHTING and RENDER_FLAGS_DEPTH_CUE give each face another
 *       table in place of this one, so light_mesh_xform stops on an assert with
 *       either on. For the first there is light_mesh_base_lights_set.
 *
 * What is worked out, and when. light_mesh_update works out a light when it, or
 * the mesh, has moved since the last time; one that only changed its colour
 * takes the sums alone, and one that did neither nothing. A light whose sphere
 * doesn't meet the mesh's (mesh_t bound) costs a test. Only the tables of the
 * faces whose light changed are written. The program says which lights to look
 * at, so with several moving it can take one a frame in turns. A light whose
 * sphere meets the mesh's costs something for each point, more for each it
 * reaches, and more for each table it writes: sdk/README.md has the figures.
 * Only the master works them out */
/** Gives a mesh in one place its point lights (#958): its faces get Gouraud
 * tables of their own, a face's its number from vram_base, and attributes that
 * name them. No light is on it yet. Everything passed stays the program's and
 * must stay while light_mesh is used; the mesh is read as it is now, so
 * tlist_mesh_place comes before. It writes the tables at once, by the CPU
 *
 * @param light_mesh What the other calls take.
 * @param mesh The mesh. It has a bounding sphere, and normals of its points or of its faces.
 * @param gourauds The tables its attributes name, satasset's `<symbol>_gourauds`, or NULL when it has none.
 * @param attributes Room for one a face.
 * @param weights Room for LIGHT_MESH_WEIGHTS(faces, points_count) words.
 * @param points_count How many lights, 1 to LIGHT_POINTS_MAX.
 * @param vram_base Where the faces' tables go in VDP1 VRAM, 8 bytes each, on an 8-byte boundary.
 *
 * ### Example
 * @code{.c}
 * extern const mesh_t room; // satasset's, of 60 faces
 * extern const vdp1_gouraud_table_t room_gourauds[57];
 * static light_mesh_t room_light;
 * static attribute_t room_light_attributes[60];
 * static uint32_t room_light_weights[LIGHT_MESH_WEIGHTS(60, 2)];
 * light_mesh_init(&room_light, &room, room_gourauds, room_light_attributes, room_light_weights, 2, VDP1_VRAM(0x70000));
 * @endcode
 */
extern void light_mesh_init(light_mesh_t *light_mesh, const mesh_t *mesh,
  const vdp1_gouraud_table_t *gourauds, attribute_t *attributes,
  uint32_t *weights, uint32_t points_count, vdp1_vram_t vram_base);
/** Works out the point lights that changed on a mesh (#958) and writes the
 * tables of the faces whose light did. By the CPU and at once, so when the VDP1
 * isn't drawing, as lamp_group_set: between vdp1_sync_wait() and the next
 * vdp1_sync_render(), or in the automatic interval after
 * vdp1_sync_draw_wait()
 *
 * Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
 *
 * @param light_mesh light_mesh_init's.
 * @param world_matrix The mesh's, a rotation and a translation: a matrix that scales stops on an assert.
 * @param points The lights, as many as light_mesh_init was told. A reach and twice the mesh's radius are less than
 *     32768 units together.
 * @param which A bit a light: the ones to look at. The others stay as they were last worked out, even if the mesh moved.
 * @return How many tables it wrote.
 *
 * ### Example
 * @code{.c}
 * extern light_mesh_t room_light;
 * extern light_point_t lights[2]; // moved by the program
 * extern fix16_mat43_t room_world;
 * extern uint32_t frame;
 * vdp1_sync_wait();
 * light_mesh_update(&room_light, &room_world, lights, 1 << (frame % 2)); // one a frame, in turns
 * light_mesh_xform(&room_light, &room_world);
 * @endcode
 */
extern uint32_t light_mesh_update(light_mesh_t *light_mesh,
  const fix16_mat43_t *world_matrix, const light_point_t *points,
  uint32_t which);
/** Gives a light_mesh_t the directional lights on (light_dir_set,
 * light_toggle) as the light under its point lights, in place of the tables
 * light_mesh_init was given (#958): each entry is what RENDER_FLAGS_LIGHTING
 * would give the corner. It is worked out by this call alone, so a mesh and a
 * sun that stand still pay for it once; call it again when either turns. It
 * writes every face's table, when light_mesh_update may
 *
 * @param light_mesh light_mesh_init's.
 * @param world_matrix The mesh's.
 * @param gourauds Room for a table a face, which must stay while light_mesh is used.
 *
 * ### Example
 * @code{.c}
 * extern light_mesh_t car_light;
 * extern fix16_mat43_t car_world;
 * static vdp1_gouraud_table_t car_sun[80];
 * light_toggle(0, true);
 * light_mesh_base_lights_set(&car_light, &car_world, car_sun);
 * @endcode
 */
extern void light_mesh_base_lights_set(light_mesh_t *light_mesh,
  const fix16_mat43_t *world_matrix, vdp1_gouraud_table_t *gourauds);
/** Transforms and draws a mesh with its point lights (#958): render_mesh_xform
 * of the program's own mesh while no light is on it, to the same commands, and
 * of the lit one while one is. gst_set's base stays. A face that is cut, or
 * turned on the screen's edge, takes a table of light_gst_set's pool, as any
 * Gouraud face does
 *
 * @param light_mesh light_mesh_init's.
 * @param world_matrix The mesh's.
 *
 * ### Example
 * @code{.c}
 * extern const light_mesh_t room_light;
 * extern fix16_mat43_t room_world;
 * light_mesh_xform(&room_light, &room_world);
 * @endcode
 */
extern void light_mesh_xform(const light_mesh_t *light_mesh,
  const fix16_mat43_t *world_matrix);

/* Flat lighting (#574), with RENDER_FLAGS_FLAT_LIGHTING: each face of a mesh
 * whose CMDCOLR is its colour, an untextured face with an RGB code (bit 15
 * set), is drawn in one colour, from the lights on (light_dir_set,
 * light_color_set, light_toggle) and the face's normal n, the mesh's
 * polygon_normals[i]. In fix16, each dot product a 64-bit sum of the three
 * products floored by 2^16 (fix16_vec3_dot):
 *
 *   W       = L R: L's row l is light l's direction when it is on and 0 when
 *             it is off, R the world matrix's rotation, so row l of W is
 *             light l turned into the mesh's axes (fix16_mat33_mul)
 *   reach_l = max(0, -(W_l . n))
 *   e_c     = the whole part of min(max(C_c . reach, 0), 31), C_c the colour
 *             matrix's row c: light l's channel c in column l
 *             (light_color_set), as a whole number in fix16
 *   out_c   = min(max(color_c + e_c - 16, 0), 31)
 *
 * for each channel c of the face's colour, red in bits 4-0, green 9-5 and
 * blue 14-10; bit 15 stays set. e_c is the entry RENDER_FLAGS_LIGHTING gives a
 * vertex with normal n in its Gouraud table, and out_c the colour the VDP1
 * draws from that entry (VDP1 User's Manual ST-013-R3, Gouraud Shading
 * Processing, page 64, Table 5.3: the entry less 10H added, kept in
 * 00H..1FH), so a face lit flat is drawn as one lit by vertex whose four
 * normals are its own. The VDP1 calculates colour only on an RGB code (§6.4
 * Color Calculation, page 93), and a textured face's CMDCOLR is not its
 * colour: any other face is drawn as the mesh has it, and with no light on no
 * face is lit. R n is the turned normal only when R is a rotation */

/** The rule flat lighting lights a face by (#580). LIGHT_FLAT_RULE_SUM, the
 * default, is the one above. LIGHT_FLAT_RULE_ONE_LEVEL takes light id alone,
 * when it is on (with it off no face is lit), and its direction's colour
 * (light_color_set) is not read: with d = W_id . n, row id of W above dotted
 * with the face's normal,
 *
 *   level   = (10000H - d) / 1000H from the face's front,
 *             (10000H + d) / 1000H from its back, floored, kept in 0..31
 *   out_c   = min(max(color_c + level - 16, 0), 31), bit 15 set
 *
 * (light_level_one and light_level_color, mic3d/shade_rules.h, which a
 * program may call on its own). The level is a Gouraud entry: 16, a light at
 * a right angle to the normal, leaves the colour as it is, and a normal
 * against the light seen from the front adds 15. The side seen is the
 * screen's: the back is the side the back face test culls (a face drawn from
 * both sides, PLANE_TYPE_DOUBLE, seen with its corners turned the other way
 * on the screen), and a cut face's is that of what is left of it. It lights
 * the faces the sum lights, untextured with an RGB code. Set before a mesh,
 * it is that mesh's
 *
 * @param rule The flat lighting rule to use.
 * @param id The light index for LIGHT_FLAT_RULE_ONE_LEVEL; must be less than LIGHT_COUNT.
 *
 * ### Example
 * @code{.c}
 * light_flat_rule_set(LIGHT_FLAT_RULE_ONE_LEVEL, 0); // the faces lit by light 0's level alone
 * @endcode
 */
extern void light_flat_rule_set(light_flat_rule_t rule, light_id_t id);

/** Depth cueing (#574), with RENDER_FLAGS_DEPTH_CUE: each face takes one of
 * count Gouraud tables at gst_base in VDP1 VRAM, its depth's level's, in
 * CMDGRDA, and Gouraud shading in CMDPMOD (bit 2), whether or not the mesh
 * gives it, but for the faces the cue leaves alone (#1237): those in shadow
 * mode (colour calculation 1, which with Gouraud shading would be 5, prohibited:
 * VDP1 User's Manual ST-013-R3, §6.3), those with MSB ON, and those of codes
 * that aren't RGB (a sprite of a colour bank, a polygon whose colour has bit 15
 * clear). Such a face's command keeps its mode and its mesh's own CMDGRDA:
 * RENDER_FLAGS_LIGHTING lights no face of a mesh with the cue on. A sprite of
 * a lookup table takes the cue, so a program that cues one gives its table RGB
 * codes. near and far are distances in front of the eye, in units, near less
 * than far. A face's depth is the sort list it is sorted into (its sort type
 * over its corners; a cut face's quads each their own), 0 at the near plane
 * and the last at the far plane (render_near_level_set,
 * render_far_level_set, render_sort_depth_set):
 *
 *   key(d)  the sort list a corner at distance d in front of the eye goes to
 *   k0      = key(near), k1 = key(far), span = max(k1 - k0, 1)
 *   step    = count * 2^16 / span, rounded toward zero (fix16_div, the CPU's
 *             divider)
 *   level   = (depth - k0) * step / 2^16, floored (fix16_mul), kept from 0 to
 *             count - 1
 *   CMDGRDA = (gst_base - VDP1 VRAM's start) / 8 + level (VDP1 User's Manual
 *             ST-013-R3, §6.8, page 106)
 *
 * So a face at near or nearer takes the first table, one at far or farther
 * the last, and those between are spread evenly over the levels. k0 and k1
 * are worked out again for each mesh, so they follow the planes and the sort
 * lists as they are then. The tables are the program's, each on an 8-byte
 * boundary and all before VRAM's end (§5.4, page 66), and a level's is sent
 * as it is, whichever way the face's corners go out (turned for the screen's
 * sides, a cut face's quads): one with four equal entries shades the face
 * evenly. A face has one CMDGRDA, so the depth cue's level replaces the
 * mesh's own table and RENDER_FLAGS_LIGHTING's
 *
 * @param gst_base The VRAM address of the first Gouraud table; must be on an 8-byte boundary.
 * @param count The number of Gouraud tables; must not be zero.
 * @param near The near plane distance in front of the eye, in units.
 * @param far The far plane distance in front of the eye, in units; must be greater than near.
 *
 * ### Example
 * @code{.c}
 * vdp1_vram_partitions_t partitions;
 * vdp1_vram_partitions_get(&partitions);
 * // 16 Gouraud tables the program wrote at the Gouraud partition, nearest first
 * render_depth_cue_set((vdp1_vram_t)partitions.gouraud_base, 16, FIX16(10.0), FIX16(400.0));
 * @endcode
 */
extern void render_depth_cue_set(vdp1_vram_t gst_base, uint32_t count,
  fix16_t near, fix16_t far);

/** The depth cue's levels by a shift (#580), in place of the even spread
 * above until render_depth_cue_set: 2^levels_log2 Gouraud tables at gst_base
 * over 2^range_log2 sort lists from near's, k0 = key(near) as above, each
 * level 2^(range_log2 - levels_log2) sort lists deep:
 *
 *   level   = (depth - k0) / 2^(range_log2 - levels_log2), floored, kept
 *             from 0 to 2^levels_log2 - 1 (with range_log2 below
 *             levels_log2, times 2^(levels_log2 - range_log2))
 *   CMDGRDA = (gst_base - VDP1 VRAM's start) / 8 + level
 *
 * (render_depth_shift_grda, mic3d/shade_rules.h). A face at near or nearer
 * takes the first table and one 2^range_log2 sort lists past it or farther
 * the last. The tables are the program's, as above: levels_log2 is at most
 * 16, VDP1 VRAM's 512 KiB of 8-byte tables (§5.4, page 66)
 *
 * @param gst_base The VRAM address of the first Gouraud table; must be on an 8-byte boundary.
 * @param near The near plane distance in front of the eye, in units.
 * @param range_log2 The log2 of the number of sort lists the range spans.
 * @param levels_log2 The log2 of the number of Gouraud tables; at most DEPTH_CUE_LEVELS_LOG2_MAX.
 *
 * ### Example
 * @code{.c}
 * vdp1_vram_partitions_t partitions;
 * vdp1_vram_partitions_get(&partitions);
 * // 2^4 tables over 2^8 sort lists from 10 units in front of the eye
 * render_depth_cue_shift_set((vdp1_vram_t)partitions.gouraud_base, FIX16(10.0), 8, 4);
 * @endcode
 */
extern void render_depth_cue_shift_set(vdp1_vram_t gst_base, fix16_t near,
  uint32_t range_log2, uint32_t levels_log2);

/** The depth cue from a table of colours (#1141), with RENDER_FLAGS_DEPTH_CUE,
 * for a fog with a colour of its own, which a Gouraud table can't be: it adds
 * the same to any colour, and a fog takes each towards its own. Each face with
 * no texture (flags.use_texture false) gets its CMDCOLR from colors, a row for
 * each colour and an entry in it for each level, and no Gouraud shading (its
 * CMDPMOD's bit 2 clear, whatever the mesh gives it):
 *
 *   CMDCOLR = colors[row * levels_count + level]
 *
 * row is the face's attribute's texture_slot, which nothing else reads of a
 * face with no texture, so palette_data keeps the face's own colour and the
 * mesh draws as before with this cue off; with it on, its palette_data isn't
 * read, and no face is lit flat. level is the depth cue's: render_depth_cue_set's
 * with levels_count tables, the sort list of the face's depth (a cut face's
 * quads each their own) spread evenly from near to far, kept from 0 to
 * levels_count - 1. An entry of 0000H (no RGB code, ST-013-R3, §6.4, page 93)
 * leaves the face, or the quad, out of the list: a level that is all fog, over a
 * background of the fog's colour, costs nothing to draw. A face with a texture is
 * drawn as the mesh has it.
 *
 * The table is read while the meshes are drawn, in the program's memory: it
 * must hold levels_count entries for each row any face names, and stay as it is
 * from a mesh's call to the end of it (render_meshes_xform and the split run it
 * on both SH-2s). render_depth_cue_set and render_depth_cue_shift_set go back to
 * the Gouraud tables.
 *
 * @param colors The table, levels_count entries a row.
 * @param levels_count The entries of a row; must not be zero.
 * @param near The distance in front of the eye of the first level, in units.
 * @param far The distance in front of the eye of the last level, in units; must be greater than near.
 *
 * ### Example
 * @code{.c}
 * // 4 colours by 64 levels, worked out once towards the fog's
 * static rgb1555_t fog[4][64];
 * render_depth_cue_colors_set(&fog[0][0], 64, FIX16(10.0), FIX16(400.0));
 * // a face of colour 2: attributes[f].texture_slot = 2
 * @endcode
 */
extern void render_depth_cue_colors_set(const rgb1555_t *colors,
  uint32_t levels_count, fix16_t near, fix16_t far);

/** render_depth_cue_colors_set with the levels by a shift, render_depth_cue_shift_set's:
 * 2^levels_log2 entries a row over 2^range_log2 sort lists from near's, a level
 * each 2^(range_log2 - levels_log2) of them, held at the last one past it. A
 * level the program wants the cue to stop at, short of the last, is the same
 * colour repeated to the end of the row.
 *
 * @param colors The table, 2^levels_log2 entries a row.
 * @param near The distance in front of the eye of the first level, in units.
 * @param range_log2 The log2 of the number of sort lists the levels span.
 * @param levels_log2 The log2 of the entries of a row; at most 16, and at most range_log2 + 14.
 *
 * ### Example
 * @code{.c}
 * // 8 colours by 256 levels, a level each sort list from 20 units in front of the eye
 * static rgb1555_t fog[8][256];
 * render_depth_cue_colors_shift_set(&fog[0][0], FIX16(20.0), 8, 8);
 * @endcode
 */
extern void render_depth_cue_colors_shift_set(const rgb1555_t *colors,
  fix16_t near, uint32_t range_log2, uint32_t levels_log2);

/**
 * Sets the VRAM base address for Gouraud shading tables and calculates the slot base.
 *
 * @param vram_base The VRAM address for the Gouraud table pool.
 *
 * ### Example
 * @code{.c}
 * gst_set(VDP1_VRAM(0x70000));
 * @endcode
 */
extern void gst_set(vdp1_vram_t vram_base);
/**
 * Clears the Gouraud shading table base address by setting it to zero.
 *
 * ### Example
 * @code{.c}
 * gst_unset();
 * @endcode
 */
extern void gst_unset(void);
/**
 * Copies Gouraud shading tables to the VRAM address set by gst_set.
 *
 * The tables may be in work RAM-H or on the A-bus (a RAM or ROM cartridge), sent by the SCU's DMA, or in low work RAM,
 * which the SCU's DMA doesn't reach, sent by the CPU's DMAC channel 0; cached or cache-through. Anywhere else stops
 * with an assert naming the address (#1195). The same holds for light_gst_set's tables. They must stay as they are
 * until gst_put_wait returns.
 *
 * @param gouraud_tables The tables to copy.
 * @param put_count The number of tables to copy.
 *
 * ### Example
 * @code{.c}
 * extern vdp1_gouraud_table_t my_tables[4]; // the program's own, filled before
 * gst_put(my_tables, 4);
 * @endcode
 */
extern void gst_put(const vdp1_gouraud_table_t *gouraud_tables,
    uint32_t put_count);
/**
 * Waits for the transfers gst_put (and the lights' __light_gst_put) started since the last wait: one on the CPU's DMAC,
 * one on the SCU's DMA, or both when tables came from low work RAM and from work RAM-H or the A-bus. A transfer it has
 * waited for is forgotten, so the next wait without a gst_put returns at once (#113).
 *
 * ### Example
 * @code{.c}
 * gst_put_wait();
 * @endcode
 */
extern void gst_put_wait(void);

__END_DECLS

#endif /* _MIC3D_H_ */
