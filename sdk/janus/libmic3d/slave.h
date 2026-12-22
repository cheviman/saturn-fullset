/**
 *    Name:         slave.h
 *    Description:  libmic3d's hand-off to the slave SH-2 (#115): the slave's job, posting it and waiting for it,
 *                  and the end of a frame for the slave's time. Since #871 the job takes the mesh's last faces too,
 *                  each left for the master to join in face order.
 *    Version:      0.3.0
 *    Created:      27-11-2026
 *    Modified:     21-12-2026 (0.3.0: what a face reads, once a mesh, #928)
 *                  17-12-2026 (0.2.0: the slave's faces, #871)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SLAVE_H_
#define _MIC3D_SLAVE_H_

#include <stdbool.h>
#include <stdint.h>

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
// An 8-bit frame buffer, whose commands are checked (display.h), under DEBUG.
#define FACES_BYTE_DOTS	0x20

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
} faces_t;

// A face of the slave's: the master works it out itself, in its place (render.c's _face_run says which).
#define SPLIT_FACE_DEFER	0x01
// Lit: its table's entries are in colors, and the master takes it a table of the pool.
#define SPLIT_FACE_LIT		0x02
// Textured: its command table's CMDSRCA and CMDSIZE are written.
#define SPLIT_FACE_TEXTURED	0x04

// A face the slave worked out, for the master to join (render.c's _faces_join).
typedef struct split_face {
	// The words _face_run writes: the master copies those and no others.
	vdp1_cmdt_t cmdt;
	// Its sort list.
	int32_t depth;
	// Its index in the mesh.
	uint32_t face;
	uint32_t flags;
	// Lit: its table's entries, in the order its corners go out.
	rgb1555_t colors[4];
} split_face_t;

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

// render.c: the slave's faces, from the job, in the slave's pipeline, to records. Returns how many it wrote.
uint32_t __faces_split_xform(const slave_job_t *job, pipeline_t *pipeline, split_face_t *records);

#endif /* !_MIC3D_SLAVE_H_ */
