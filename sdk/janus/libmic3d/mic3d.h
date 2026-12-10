/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_H_
#define _MIC3D_H_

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
 *                              near clip bit
 *   model_list_t               the command written in the memory the program's
 *                              list gives (draw_list_work_drawn, liblayer2d)
 *
 * with one light's level and the depth cue by a shift (#580) for the faces
 * whose bits ask. The model's records are read where the program's layout
 * says (model_attribute_layout_t). render_mesh_xform doesn't call them, and
 * what it draws is as it was */
#include <mic3d/model_draw.h>

#define TEXTURE_SIZE(w, h)       ((uint16_t)((((w) >> 3) << 8) | ((h) & 255)))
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
 * once, as in any other mode */

/* A frame holds as many commands (one for each face drawn, each quad of a cut
 * one, each piece and each command inserted) as the smaller of two limits
 * (#372). The program's command table region (vdp1_vram_partitions_set, before
 * the frame's first command) holds its tables but the 3 of them libmic3d's
 * preamble takes: 2045 of Janus's default 2048. The work area holds
 * CONFIG_MIC3D_CMDT_COUNT less one: 2047. One command more stops on an assert
 * that names the limit and its size */
extern void mic3d_init(workarea_mic3d_t *workarea);

extern void camera_type_set(camera_type_t type);
extern void camera_lookat(const camera_t *camera);
extern void camera_moveto(const camera_t *camera);
extern fix16_mat43_t *camera_matrix_get(void);

/* RENDER_CPUS_SPLIT posts the slave's half of each mesh's points as a job of
 * Janus's job system (cpu/job.h, #49), which shares the slave with the
 * program's own jobs. If the program hasn't started it (cpu_jobs_init),
 * RENDER_CPUS_SPLIT does, and the job system then keeps cpu_dual's entries and
 * notifications: RENDER_CPUS_MASTER only stops posting and gives nothing back,
 * so a program that also wants the slave gives it jobs, and sets no entry of
 * its own (cpu_dual_slave_set) after this. While a mesh is drawn split the slave
 * must be one of the job system's workers (cpu_jobs_workers_set); if the job
 * table is full, drawing it first does the program's jobs, some of them on
 * the master (cpu_jobs_wait) */
extern void render_cpus_set(render_cpus_t cpus);
/* The slave's time for libmic3d's work in the last frame (up to the last
 * render_end), on the slave's own FRT: read with cpu_perf_ticks_get or
 * cpu_perf_us_get */
extern const cpu_perf_t *render_slave_perf_get(void);

extern void render_enable(render_flags_t flags);
extern void render_disable(render_flags_t flags);
extern void render_flags_set(render_flags_t flags);
extern void render_perspective_set(angle_t fov_angle);
extern void render_orthographic_set(fix16_t scale);
extern void render_near_level_set(uint32_t level);
extern void render_far_level_set(uint32_t level);
extern void render_sort_depth_set(sort_list_t *sort_list_buffer, uint16_t count);
extern void render_end(void);
/* The commands the last render_end gave the VDP1: the meshes' faces it drew
 * (culled ones are not there) and the program's own (render_cmdt_insert), not
 * the clear polygon nor the list's own commands; 0 before the first (#417) */
extern uint32_t render_cmdt_count_get(void);
extern void render_mesh_xform(const mesh_t *mesh,
  const fix16_mat43_t *world_matrix);
/* A copy of cmdt goes in the sort at depth_z, a view-space z (negative in
 * front), unless all it draws is past one side of the screen: worked out from
 * the words its command reads, its four vertices, a normal sprite's A and
 * size, a scaled sprite's two vertices or zoom point and display width, a
 * line's two ends, and no other (#335). A command with four vertices (a
 * distorted sprite, a polygon, a polyline) whose vertex A is off the screen is
 * turned in the copy so that A is on it, the other commands never are; with
 * Gouraud shading on the turned copy points at a table of
 * light_gst_set's pool with cmdt's entries turned the same way (#312), so a
 * program that inserts Gouraud commands sets that pool, lit or not. cmdt and
 * its own table are never changed */
extern void render_cmdt_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z);
extern void render_cmdt_nocheck_insert(const vdp1_cmdt_t *cmdt,
  fix16_t depth_z);
/* A program's point projected as a mesh's point is (#396): with either camera
 * its screen point is the vertex a mesh with that point and that world matrix
 * would have, y included, so a command placed on it lands on the mesh; past
 * int16_t's range it is held at the end it is past, as a mesh's is (#142).
 * depth_value is the perspective's screen distance over z, or the
 * orthographic camera's z */
extern void render_point_xform(const fix16_mat43_t *world_matrix,
  const fix16_vec3_t *point, xform_t *xform);
extern void render_points_xform(const fix16_mat43_t *world_matrix,
  const fix16_vec3_t *points, xform_t *xforms, uint32_t count);

/* Draws each textured face that has a corner less than distance in front of
 * the eye, and whose texture has pieces (tlist_pieces_set), as that many
 * faces, each with its own piece of the character (#147): the VDP1 maps a
 * character onto a quad with no perspective, which near the eye is far from
 * right, and less so on each piece. Every piece is a face of its own from the
 * near plane on (its cuts, its culls, its sort), and with lighting or Gouraud
 * shading takes a table of light_gst_set's pool. RENDER_SUBDIVIDE_NEVER, the
 * default, draws every face whole and RENDER_SUBDIVIDE_ALWAYS none that has
 * pieces; set before a mesh, it is that mesh's. The orthographic camera has no
 * perspective to gain from it */
#define RENDER_SUBDIVIDE_NEVER  ((fix16_t)0)
#define RENDER_SUBDIVIDE_ALWAYS ((fix16_t)INT32_MAX)
extern void render_subdivide_set(fix16_t distance);

/* Sets the texture list and leaves it with no pieces */
extern void tlist_set(const texture_t *textures, uint16_t count);
extern const texture_t *tlist_get(void);
/* The pieces of the texture list's textures, by texture slot (#147): those of
 * a slot past count, or of any with NULL, are none */
extern void tlist_pieces_set(const texture_pieces_t *pieces, uint16_t count);
/* Makes the pieces of a texture whose character, of color_mode, is already in
 * VDP1 VRAM. One column takes no more VRAM, since each piece is some of the
 * character's own rows. With more columns the character is copied to vram_base
 * column by column, as many bytes as it has, and the whole one stays where it
 * is. columns and rows divide the character into pieces of whole dots, each a
 * multiple of 8 dots wide and of 32 bytes in all, or it stops on an assert. A
 * character with end codes can't be cut in columns: each piece starts counting
 * them again. Returns the bytes used from vram_base */
extern uint32_t tlist_pieces_make(texture_pieces_t *pieces,
  const texture_t *texture, vdp1_cmdt_cm_t color_mode, uint32_t columns,
  uint32_t rows, vdp1_vram_t vram_base);

extern void light_gst_set(vdp1_gouraud_table_t *gouraud_tables, uint32_t count,
  vdp1_vram_t vram_base);
extern void light_dir_set(light_id_t id, const fix16_vec3_t *dir);
extern void light_color_set(light_id_t id, rgb1555_t color);
extern void light_toggle(light_id_t id, bool enabled);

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

/* The rule flat lighting lights a face by (#580). LIGHT_FLAT_RULE_SUM, the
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
 * it is that mesh's */
extern void light_flat_rule_set(light_flat_rule_t rule, light_id_t id);

/* Depth cueing (#574), with RENDER_FLAGS_DEPTH_CUE: each face takes one of
 * count Gouraud tables at gst_base in VDP1 VRAM, its depth's level's, in
 * CMDGRDA, and Gouraud shading in CMDPMOD (bit 2), whatever the mesh gives
 * it. near and far are distances in front of the eye, in units, near less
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
 * mesh's own table and RENDER_FLAGS_LIGHTING's */
extern void render_depth_cue_set(vdp1_vram_t gst_base, uint32_t count,
  fix16_t near, fix16_t far);

/* The depth cue's levels by a shift (#580), in place of the even spread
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
 * 16, VDP1 VRAM's 512 KiB of 8-byte tables (§5.4, page 66) */
extern void render_depth_cue_shift_set(vdp1_vram_t gst_base, fix16_t near,
  uint32_t range_log2, uint32_t levels_log2);

extern void gst_set(vdp1_vram_t vram_base);
extern void gst_unset(void);
extern void gst_put(const vdp1_gouraud_table_t *gouraud_tables,
    uint32_t put_count);
extern void gst_put_wait(void);

__END_DECLS

#endif /* _MIC3D_H_ */
