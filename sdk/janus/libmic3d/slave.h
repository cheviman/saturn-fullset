/**
 *    Name:         slave.h
 *    Description:  libmic3d's hand-off to the slave SH-2 (#115): the slave's job, posting it and waiting for it,
 *                  and the end of a frame for the slave's time. Since #871 the job takes the mesh's last faces too,
 *                  each left for the master to join in face order.
 *    Version:      0.7.0
 *    Created:      27-11-2026
 *    Modified:     28-12-2026 (0.7.0: a mesh's matrices in faces_t, and the job's parts apart for batch.c, #1125)
 *                  28-12-2026 (0.6.0: a record kept for a quad of the limit's cut, #1124)
 *                  24-12-2026 (0.5.0: what a flat face's light is read from, once a mesh, #1030)
 *                  24-12-2026 (0.4.0: a face can take several records, in pieces or cut, #1014)
 *                  21-12-2026 (0.3.0: what a face reads, once a mesh, #928)
 *                  17-12-2026 (0.2.0: the slave's faces, #871)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SLAVE_H_
#define _MIC3D_SLAVE_H_

#include <stdbool.h>
#include <stdint.h>

#include <cpu/job.h>
#include <cpu/perf.h>

#include "light.h"
#include "points.h"
#include "render.h"

// The lights give each face a table of light_gst_set's pool (__light_enabled).
#define FACES_LIT	0x01
// Flat lighting and the depth cue (shade.c), and with the first the side a face is seen from (#580).
#define FACES_FLAT	0x02
#define FACES_CUED	0x04
#define FACES_SIDED	0x08
// render_subdivide_set's distance is set: a textured face may be drawn as pieces (#147).
#define FACES_SUBDIVIDE	0x10
// A textured face may be drawn in pieces libmic3d picks, for its texture would slide (#959, subdivide.h).
#define FACES_SUBDIVIDE_AUTO	0x40
// An 8-bit frame buffer, whose commands are checked (display.h), under DEBUG.
#define FACES_BYTE_DOTS	0x20
// The depth cue from the program's table of colours (#1141, shade.c), in place of FACES_CUED and of FACES_FLAT.
#define FACES_CUE_COLORS	0x80

// What a mesh's faces share, worked out once by the master (render_mesh_xform) and run by both CPUs.
typedef struct faces {
	// The mesh's faces and the points' results they read: each loop (_faces_master, __faces_split_xform) keeps
	// them in a copy of its own, so a face doesn't load them again through libmic3d's state (#871).
	const polygon_t *polygons;
	const attribute_t *attributes;
	const depth_value_t *depth_values;
	const screen_point_t *screen_points;
	// The lights' colours of the points, tlist_set's textures, and what gst_set's address adds to a face's slot.
	const rgb1555_t *colors;
	const texture_t *textures;
	uint32_t gst_slot_base;
	// FACES_*, what a face goes through besides: a bit each, so a plain mesh's faces test them together (#928).
	uint32_t modes;
	// The mesh, its view matrix and its world light matrix: what a cut face and a face lit flat read. Not through
	// libmic3d's state, which the master changes under the slave's feet while it draws meshes of its own (#1125).
	const mesh_t *mesh;
	const fix16_mat43_t *view_matrix;
	const fix16_mat33_t *light_matrix;
	// Lit flat (#1030): from a face to its normal, in bytes, a face and a normal being the same size; and with one
	// light's level (FACES_SIDED) the light's direction in the mesh's axes.
	intptr_t normals_offset;
	const fix16_vec3_t *flat_row;
	// With FACES_CUE_COLORS (#1141): the table and its entries a row, and the cue's near sort list and the levels a
	// sort list is, in fix16, for both forms of the cue (__shade_cue_update). As normals_offset, given so no face
	// looks for them through libmic3d's state.
	const rgb1555_t *cue_colors;
	uint32_t cue_levels;
	int32_t cue_key;
	fix16_t cue_step;
} faces_t;

static_assert(sizeof(polygon_t) == sizeof(fix16_vec3_t));

// A face of the slave's the master works out itself, in its place (render.c's _face_run and _face_split say which).
#define SPLIT_FACE_DEFER	0x01
// Lit: its table's entries are in colors, and the master takes it a table of the pool.
#define SPLIT_FACE_LIT		0x02
// Textured: its command table's CMDSRCA and CMDSIZE are written.
#define SPLIT_FACE_TEXTURED	0x04
// No command, only a note: a face of which nothing is on the screen.
#define SPLIT_FACE_SKIP		0x08
// No command and no note: a record kept for a quad of the inner guard's cut (#1124) that the cut did not make.
#define SPLIT_FACE_EMPTY	0x10
// What the master does for the pieces of the face whose first record this is (subdivide.h's note), over these bits.
#define SPLIT_FACE_NOTE_SHIFT	16

// A face the slave worked out, or a quad of one it cut or drew as pieces (#1014), for the master to join (render.c's
// _faces_join).
// Three lines of the cache, for the master's purge and its reads: a command table asks for 32 bytes' alignment, which
// only the VDP1's need, and would make them four.
typedef vdp1_cmdt_t split_cmdt_t __aligned(16);

struct split_face {
	// The words _face_run writes: the master copies those and no others.
	split_cmdt_t cmdt;
	// Lit: its table's entries, in the order its corners go out.
	rgb1555_t colors[4];
	union {
		// Its sort list.
		int32_t depth;
		// SPLIT_FACE_DEFER: its index in the mesh.
		uint32_t face;
	};
	uint32_t flags;
} __aligned(16);

static_assert(sizeof(split_face_t) == 48);

// The slave's job for a mesh: its part of the points, then, when faces_count isn't 0, faces faces_first to
// faces_first + faces_count - 1, once the master's points are done (__slave_faces_go).
typedef struct slave_job {
	points_job_t points;
	faces_t faces;
	uint32_t faces_first;
	uint32_t faces_count;
} slave_job_t;

// The slave's job, for the master to fill before __slave_job_post.
slave_job_t *__slave_job_get(void);
// Hands the job to the slave, which works it out while the master does its own part.
void __slave_job_post(void);
// Hands the slave a job of libmic3d's that runs run(arg), arg_size bytes of it purged from the slave's cache first,
// and __slave_job_wait waits for it as for a mesh's (batch.c's).
void __slave_run_post(cpu_job_run_t run, void *arg, uint32_t arg_size);
// On the slave, at the start of a job of libmic3d's: its counters and its DIVU's handler.
void __slave_job_start(void);
// The counter the slave's time of this frame goes to.
cpu_perf_t *__slave_perf_get(void);
// The slave's records, CONFIG_MIC3D_SPLIT_RECORDS_COUNT of them, and its pipeline: free while no mesh is split.
split_face_t *__slave_records_get(void);
pipeline_t *__slave_pipeline_get(void);
// Waits for the slave to end the job posted last.
void __slave_job_wait(void);
// The master's points are done: the slave may go on to its faces.
void __slave_faces_go(void);
// Waits for the slave's points, when the job goes on to faces.
void __slave_points_wait(void);
// After __slave_job_wait: the faces the slave wrote and how many, purged from this CPU's cache first.
const split_face_t *__slave_faces_get(uint32_t *count);
// The frame's end (render_end): the slave's time since the last one becomes what render_slave_perf_get gives.
void __slave_frame_end(void);

// render.c, for batch.c (#1125): the records of a mesh's faces into the command tables and the sort; pipeline and
// faces are read only for a face left to the master (SPLIT_FACE_DEFER).
void __faces_records_join(pipeline_t *pipeline, const faces_t *faces, const split_face_t *records, uint32_t count);
// Whether the settings let the slave do a whole mesh: none that needs what only the master has for one.
bool __render_batch_modes_ok(void);
// A mesh of the batch drawn by the master alone, the slave busy with others.
void __render_batch_mesh_draw(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
// On the slave, once a job: what every mesh of the batch has the same, from the job's own pools (screen_points,
// depth_values and colors, set by the caller).
void __render_batch_slave_begin(slave_job_t *job);
// On the slave, a mesh's job: its view and light matrices, the points' job and what the faces read.
void __render_batch_slave_setup(const mesh_t *mesh, const fix16_mat43_t *world_matrix, slave_job_t *job);

// render.c: the slave's faces, from the job, in the slave's pipeline, to records, records_count of them at most. Returns how many it wrote.
uint32_t __faces_split_xform(const slave_job_t *job, pipeline_t *pipeline, split_face_t *records,
	uint32_t records_count);

#endif /* !_MIC3D_SLAVE_H_ */
