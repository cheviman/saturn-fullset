/**
 *    Name:         dual.h
 *    Description:  libmic3d on both SH-2's test disc (#115, #14): its scene, its steps and where it leaves what it
 *                  measured, and mic3d_dual_costs' hand-off costs (#328). The one source for dual.c and dual.py,
 *                  which reads it.
 *    Version:      0.3.4
 *    Created:      27-11-2026
 *    Modified:     29-12-2026 (0.3.4: the faces' CMDCTRL as libmic3d writes it, jump assign, #1174);
 *                  24-12-2026 (0.3.3: the slave shares the cut faces and the pieces, #1014);
 *                  24-12-2026 (0.3.2: the slave's jobs in the costs, beside its starts, #600);
 *                  24-12-2026 (0.3.1: the deferred faces' scenes, #884);
 *                  24-12-2026 (0.2.1: the pad from the master's wait on, #600);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_DUAL_H
#define MIC3D_DUAL_H

// The scene: DUAL_GRIDS grids of DUAL_GRID x DUAL_GRID points, DUAL_SPACING world units apart, each a mesh of its
// own, lit by one light: enough points and faces a frame that the time of each CPU is worth reading, where
// scene.h's six meshes are mostly the per-mesh cost. Every face is double-sided and on the screen, so every frame
// draws all of them. A grid's corners are DUAL_DEPTH units deep on alternate points, so the faces aren't flat.
#define DUAL_GRID		12
#define DUAL_GRIDS		4
#define DUAL_POINTS		(DUAL_GRID * DUAL_GRID)
#define DUAL_FACES		((DUAL_GRID - 1) * (DUAL_GRID - 1))
#define DUAL_SPACING		5
#define DUAL_DEPTH		2
// The grids' centres, at (+-DUAL_CENTRE_X, +-DUAL_CENTRE_Y, 0): grid g's x sign is bit 0 of g, its y sign bit 1.
#define DUAL_CENTRE_X		32
#define DUAL_CENTRE_Y		30
// The camera at (0, DUAL_CAMERA_Y, DUAL_CAMERA_Z) looking at the origin, with -y up (scene.h's convention), 155.2
// units away. It was placed inside the 181 where fix16_vec3_normalize overflowed until #136 (docs/decisions.md has
// the measurement); it stays, because every value here is in the lists mic3d_dual hashes, and the console gave
// 7AE2063A / 4B9F85C8 for them from #137 on (#323): moved, the disc would have no console reference.
#define DUAL_CAMERA_Y		40
#define DUAL_CAMERA_Z		150
// The light, straight into the screen, white; each vertex's normal (0, 0.6, 0.8) in the grid's own space.
#define DUAL_NORMAL_Y		0.6f
#define DUAL_NORMAL_Z		0.8f
// The projection: 90 degrees (projection.py's only angle, #137), the near and far levels and the sort lists as
// scene.h has them.
#define DUAL_FOV_ANGLE		0x4000
#define DUAL_NEAR_LEVEL		7
#define DUAL_FAR_LEVEL		1
#define DUAL_SORT_LIST_COUNT	64
// A face's attribute: CMDCTRL a polygon, jump assign (0x1004), CMDPMOD with Gouraud on and its other bits as the lit scene
// discs' (0x00C4), CMDCOLR a grey, as RGB1555 components; libmic3d works out each face's Gouraud table.
#define DUAL_FACE_CTRL		0x1004
#define DUAL_FACE_PMOD		0x00C4
#define DUAL_FACE_GREY		20
// The textured scene's (DUAL_SCENE_PIECES): a distorted sprite, of RGB code, replaced.
#define DUAL_TEXTURED_CTRL	0x1002
#define DUAL_TEXTURED_PMOD	0x00E8
// libmic3d's Gouraud tables, one a face, at the start of Janus's default Gouraud partition (vdp1/vram.h: after
// the command tables and the textures), as scene.h's SCENE_GST_VRAM.
#define DUAL_LIGHT_GST_VRAM	0x7BFE0
#define DUAL_LIGHT_GST_COUNT	(DUAL_GRIDS * DUAL_FACES)
// The bytes of VDP1 VRAM a step's hash covers: the command tables Janus's default partition holds (vdp1/vram.h,
// VDP1_VRAM_DEFAULT_CMDT_COUNT of 32 bytes), then libmic3d's Gouraud tables (8 bytes each).
#define DUAL_CMDT_BYTES		(2048 * 32)
#define DUAL_GST_BYTES		(DUAL_LIGHT_GST_COUNT * 8)

// The steps: at step k grid g is turned about y by (k * DUAL_TURN + g * DUAL_PHASE) angle units, and the step is
// drawn twice, by the master alone (RENDER_CPUS_MASTER) and split (RENDER_CPUS_SPLIT), each a whole frame (the
// meshes, render_end, vdp1_sync and its wait), in the order the step's parity gives: the master alone first on
// even steps, split first on odd ones, so each way takes each position as often (counterbalanced), and what is
// read is the sign step by step. Each frame's time is the master's from its first render_mesh_xform to the end of
// render_end, and the slave's for its jobs in that frame (render_slave_perf_get). DUAL_WARMUP_STEPS go first and
// aren't recorded: the first frames pay the caches' first misses.
#define DUAL_STEPS		32
#define DUAL_WARMUP_STEPS	4
#define DUAL_TURN		64
#define DUAL_PHASE		512
#define DUAL_ORDER_MASTER_FIRST	0
#define DUAL_ORDER_SPLIT_FIRST	1

// The record, in VDP2 VRAM bank B0 (dbgio's text is in bank B1, the back screen's word at its end): longwords,
// big-endian.
//	DUAL_W_CLOCK		cpu_perf_clock_get(), for the ticks' microseconds
//	DUAL_W_STEPS		DUAL_STEPS
//	then each step k at DUAL_W_STEP + k * DUAL_STEP_WORDS:
//	  DUAL_S_ORDER		DUAL_ORDER_MASTER_FIRST or DUAL_ORDER_SPLIT_FIRST
//	  DUAL_S_MASTER_ALONE	the master's ticks drawing the step alone
//	  DUAL_S_MASTER_SPLIT	the master's ticks drawing it split
//	  DUAL_S_SLAVE_SPLIT	the slave's ticks for its jobs drawing it split
//	  DUAL_S_CLOCK_DIV	the FRT divisor the ticks are counted with (cpu_perf_t's clock_div), the master's and
//				the slave's alike (both phi/8, cpu_init.c and cpu_dual.c's _slave_init)
//	  DUAL_S_HASH_ALONE	the hash of the step's VDP1 VRAM drawn by the master alone (DUAL_CMDT_BYTES, then
//				DUAL_GST_BYTES at DUAL_LIGHT_GST_VRAM: FNV-1a, 32 bits, as tests/cdda's)
//	  DUAL_S_HASH_SPLIT	the same, drawn split
//	DUAL_W_DONE		DUAL_DONE, written last
#define DUAL_RECORD_OFFSET	0x5F000
#define DUAL_W_CLOCK		0
#define DUAL_W_STEPS		1
#define DUAL_W_STEP		2
#define DUAL_S_ORDER		0
#define DUAL_S_MASTER_ALONE	1
#define DUAL_S_MASTER_SPLIT	2
#define DUAL_S_SLAVE_SPLIT	3
#define DUAL_S_CLOCK_DIV	4
#define DUAL_S_HASH_ALONE	5
#define DUAL_S_HASH_SPLIT	6
#define DUAL_STEP_WORDS		7
#define DUAL_W_DONE		(DUAL_W_STEP + DUAL_STEPS * DUAL_STEP_WORDS)
#define DUAL_RECORD_WORDS	(DUAL_W_DONE + 1)
// mic3d_dual_costs (#328) writes after the record, a step at DUAL_W_COSTS + k * DUAL_COSTS_WORDS, what the split
// frame's hand-off cost (cpu/job.h's cpu_jobs_cost_get and cpu_jobs_slave_start_get), in FRT ticks:
//	  DUAL_C_WAIT		the master waiting for the slave, its points of a mesh or its job
//	  DUAL_C_MASTER_PURGE	the master purging the slave's results
//	  DUAL_C_SLAVE_PURGE	the slave purging its jobs' argument blocks (its FRT)
//	  DUAL_C_START		the slave's starts, from the master's notification (its FRT)
//	  DUAL_C_STARTS		how many starts
//	  DUAL_C_JOBS		the jobs the slave did: more than its starts, as a job it takes by looking, before its
//				notification comes, or right after another has no start (cpu_job.c's _slave_entry, #992)
#define DUAL_W_COSTS		DUAL_RECORD_WORDS
#define DUAL_C_WAIT		0
#define DUAL_C_MASTER_PURGE	1
#define DUAL_C_SLAVE_PURGE	2
#define DUAL_C_START		3
#define DUAL_C_STARTS		4
#define DUAL_C_JOBS		5
#define DUAL_COSTS_WORDS	6
// Then one word: the master's ticks for dual.c's DUAL_PURGE_REPS times render.c's purges of a mesh's slave half.
#define DUAL_W_PURGE		(DUAL_W_COSTS + DUAL_STEPS * DUAL_COSTS_WORDS)
// mic3d_dual_costs_pad, the control: after each job it runs, the slave waits until the master waits for that job, then
// spins this many of its FRT ticks, so the master's wait grows by these ticks a job (dual.py --pad checks it). 20,000
// ticks at phi/8 (DUAL_S_CLOCK_DIV) are 5.96 ms at 26.8 MHz, where a whole step is 8.7 ms split. Below 2^16, the FRC's
// span.
#define DUAL_PAD_TICKS		20000
// How often it looks whether the master waits, in the same ticks: 512 cycles, against the pad's 160,000. Each look is
// a read on the bus the master works through: every 16 ticks they slowed the master's own work by 1.4%.
#define DUAL_PAD_POLL_TICKS	64
#define DUAL_DONE		0x4455414CUL	/* "DUAL" */

// The special faces' discs (#884, MIC3D_DUAL_SCENE): the same grids and steps, with the faces that take more than one
// command, or a table libmic3d makes, as many as a scene can well have. The slave shares the first two since #1014
// (render.c's _face_split) and leaves the third to the master.
//	DUAL_SCENE_LIT		mic3d_dual's own: none
//	DUAL_SCENE_CUT		mic3d_dual_cut: the grids are the floors and the ceilings of a corridor the camera is in, of
//				faces a row long that go past it, so the near plane and the guard planes cut one of each
//				row, which still draws
//	DUAL_SCENE_PIECES	mic3d_dual_pieces: every face textured and drawn as DUAL_PIECES x DUAL_PIECES pieces
//	DUAL_SCENE_TURNED	mic3d_dual_turned: unlit Gouraud faces, the grids across the screen's sides, so libmic3d
//				turns the ones whose corner A is out
#define DUAL_SCENE_LIT		0
#define DUAL_SCENE_CUT		1
#define DUAL_SCENE_PIECES	2
#define DUAL_SCENE_TURNED	3
#define DUAL_PIECES		2
// Farther than any face: all of them are drawn as pieces.
#define DUAL_PIECES_DISTANCE	1000
// The cut scene's grids: DUAL_CUT_LONG times as long as wide, about DUAL_CUT_Z, and off the camera's height by
// DUAL_CUT_OFF, twice as much, and the same on the other side.
#define DUAL_CUT_LONG		12
#define DUAL_CUT_Z		-50
#define DUAL_CUT_OFF		6
// The turned scene's grids' z: nearer than the lit scene's, and past the screen's sides.
#define DUAL_TURNED_Z		90
// The textured faces' character, 16 dots a side of RGB code, and the unlit faces' Gouraud table, each in Janus's default
// texture partition.
#define DUAL_TEXTURE_VRAM	0x10000
#define DUAL_TEXTURE_SIZE	16
#define DUAL_PIECES_VRAM	0x10400
#define DUAL_UNLIT_GST_VRAM	0x20000
// After the purge's word, drawn once more split when the times are taken: the faces the slave left to the master, of the
// steps, and the ones it worked out itself (culled ones in neither).
#define DUAL_W_DEFERRED		(DUAL_W_PURGE + 1)
#define DUAL_W_JOINED		(DUAL_W_DEFERRED + 1)

// FNV-1a's 32-bit offset basis and prime (tests/cdda's).
#define DUAL_FNV_OFFSET		0x811C9DC5UL
#define DUAL_FNV_PRIME		0x01000193UL

#endif /* !MIC3D_DUAL_H */
