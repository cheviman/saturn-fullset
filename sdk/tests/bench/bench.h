/**
 *    Name:         bench.h
 *    Description:  The benchmark's values (#698), one #define a value, for main.c, scenes.c, load.c and
 *                  sdk/tests/bench.py, which reads this file: the scenes, what each one draws, and the record the disc
 *                  leaves in VDP2 VRAM. Lengths are whole units of libmic3d's world, angles are angle_t steps, 65536 a
 *                  turn, times are ticks of the FRT.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: every load begins at the same place of the drive's step, #698)
 *    Author:       Sebastian Toyos
 *
 *    The scenes don't change once a baseline is committed with them: a change here is another benchmark, so it moves
 *    BENCH_VERSION, and bench.py compares no two records of different versions.
 */

#ifndef BENCH_H
#define BENCH_H

#define BENCH_VERSION		2

// ---------- The scenes, in the order they run ----------
#define BENCH_SCENE_CPU		0	// many small lit meshes, few dots each: the transform, the light and the sort
#define BENCH_SCENE_FILL	1	// few large textured quads that cover the screen several times: the VDP1's fill
#define BENCH_SCENE_MIXED	2	// the 3D tech demo's valley (#666), its camera once round its path
#define BENCH_SCENE_TEXTURE	3	// more textures than VDP1 VRAM holds, visited in a fixed order
#define BENCH_SCENE_LOAD	4	// #34's sources, converted and packed by the build, read from the disc
#define BENCH_SCENES		5
#define BENCH_SCENES_ALL	0x1F

// A drawn scene is BENCH_FRAMES frames, each a fixed step of its path whatever the time it takes, so every build draws
// the same pictures. The first is drawn BENCH_LEAD times before the counted ones: the first list of a scene has no
// list before it, and the texture scene starts with its first pictures in place. One more is drawn at the end, for the
// VDP1's time of the last, which is known when its drawing has ended.
#define BENCH_FRAMES		64
#define BENCH_LEAD		3
#define BENCH_TAIL		2
// The disc runs all its scenes this many times, one after another: the figures of each pass start at another place in
// the field and in the refresh of the RAM, which is what moves a repeated run on the console.
#define BENCH_PASSES		3

// bench_still, for janus check (#658): one frame of each scene's path, held BENCH_STILL_FIELDS fields, one scene after
// another, and no time on the screen, so its picture is the same however fast the build is.
#define BENCH_STILL_FRAME	40
#define BENCH_STILL_FIELDS	300

// ---------- cpu ----------
// A wall of BENCH_CPU_COLUMNS x BENCH_CPU_ROWS models BENCH_CPU_DISTANCE from the eye, each turning on its own: at
// that distance a unit is 305 / 1500 of a dot (DEMO_FOV_ANGLE), so the demo's crystal (44 units, 8 faces, 6 points) is
// 9 dots tall. One in BENCH_CPU_RING_EVERY is the demo's ring (48 faces, 48 points), the one mesh here both SH-2s
// share (DEMO_SPLIT_POINTS).
#define BENCH_CPU_COLUMNS	12
#define BENCH_CPU_ROWS		10
#define BENCH_CPU_MESHES	120
#define BENCH_CPU_DISTANCE	1500
#define BENCH_CPU_STEP_X	136
#define BENCH_CPU_STEP_Y	100
#define BENCH_CPU_RING_EVERY	16
#define BENCH_CPU_SPIN		600
#define BENCH_CPU_PHASE		0x0B00

// ---------- fill ----------
// BENCH_FILL_LAYERS quads facing the camera, the far ones larger on the screen, each turned about its middle its own
// way: BENCH_FILL_HALF_X by BENCH_FILL_HALF_Y dots from the middle to the edge for the farthest and BENCH_FILL_SHRINK_*
// less for each one nearer, so every quad's rim shows and the picture tells all of them apart.
#define BENCH_FILL_LAYERS	8
#define BENCH_FILL_FAR		800
#define BENCH_FILL_STEP		50
#define BENCH_FILL_HALF_X	230
#define BENCH_FILL_HALF_Y	150
#define BENCH_FILL_SHRINK_X	14
#define BENCH_FILL_SHRINK_Y	9
#define BENCH_FILL_TURN		96
// The eye's distance from the screen in dots at DEMO_FOV_ANGLE and 352 dots: 176 / tan(30 degrees).
#define BENCH_EYE_DOTS		305

// ---------- mixed ----------
// demo3d's own scene, drawn by its own code (scenes.c), with the clock moved so that BENCH_FRAMES frames are one turn
// of its path: DEMO_PATH_TURN / DEMO_PATH_STEP / BENCH_FRAMES fields a frame.

// ---------- texture ----------
// BENCH_TEX_PICTURES pictures of BENCH_TEX_SIDE x BENCH_TEX_SIDE dots in 16-bit colour, BENCH_TEX_BYTES each, 768 KB
// in all where VDP1 VRAM's textures have 431 KB (vdp1/vram.h's default partition): they hang in BENCH_TEX_COLUMNS
// columns of BENCH_TEX_ROWS on a drum round the camera, which turns a column a frame and draws the BENCH_TEX_SEEN
// columns in front of it. So every frame needs BENCH_TEX_ROWS pictures the last one didn't, and with more pictures
// round the drum than VRAM holds none of them is still there from the turn before. liblayer2d's texture cache keeps
// them (#904), and the CPU copies each from low work RAM.
#define BENCH_TEX_SIDE		64
#define BENCH_TEX_BYTES		8192
#define BENCH_TEX_COLUMNS	32
#define BENCH_TEX_ROWS		3
#define BENCH_TEX_PICTURES	96
#define BENCH_TEX_SEEN		7
// The drum's radius, and half a picture's side on it: a column is a 32nd of a turn, so a side is
// 2 * 300 * tan(360 / 64 degrees) = 59 units.
#define BENCH_TEX_RADIUS	300
#define BENCH_TEX_HALF		29
#define BENCH_TEX_STEP_Y	59

// ---------- load ----------
// The files (load.c has their names): each loaded whole with fs_load() and its bytes hashed after, outside its time.
// The drive gives a sector every 6.67 ms (2x) whenever it is asked, so a read waits for what is left of the step it begins
// in: a file's time took up to a whole step from what the program did before it, the hash too, which isn't timed. The
// hash 0.7 to 0.9 ms faster, for its place in memory alone, made the next file as much slower (#698). So load.c reads the
// sector before the file first, not timed, and the load begins as that one comes.
#define BENCH_LOAD_FILES	11

// ---------- The record ----------
// 32-bit words, big-endian, from BENCH_RECORD_OFFSET of VDP2 VRAM (bank A0, which no screen reads here), where
// --dump writes them as vdp2-vram.bin. BENCH_W_DONE is written last. BENCH_W_FIELD is the V-blank count, which goes on
// after the end, so bench.py matches the disc's fields with the emulator's.
#define BENCH_RECORD_OFFSET	0
#define BENCH_MAGIC		0x424E4348UL	// "BNCH"
#define BENCH_DONE		0x444F4E45UL	// "DONE"
#define BENCH_W_MAGIC		0
#define BENCH_W_DONE		1
#define BENCH_W_VERSION		2
#define BENCH_W_CLOCK		3		// cpu_perf_clock_t
#define BENCH_W_CLOCK_DIV	4		// TCR's CKS1-0 of the ticks: 8 cycles a tick at 0
#define BENCH_W_RATE		5		// fields a second
#define BENCH_W_SCENES		6		// the scenes it ran, a bit each
#define BENCH_W_FIELD		7
#define BENCH_W_PROGRAM_SIZE	8		// the program's code and constants: their bytes and their hash, which the
#define BENCH_W_PROGRAM_HASH	9		// screen shows, so a photo says which build it is of
#define BENCH_W_ERRORS		10		// files that didn't load, or not the same bytes every pass
#define BENCH_W_SUMS		16
// For each pass and scene, BENCH_SUM_WORDS words from BENCH_W_SUMS + (pass * BENCH_SCENES + scene) * BENCH_SUM_WORDS.
#define BENCH_SUM_FIRST_FIELD	0		// BENCH_W_FIELD's count when the scene's first list was sent
#define BENCH_SUM_LAST_FIELD	1		// and when its last had been drawn
#define BENCH_SUM_VRAM		2		// the most VDP1 VRAM in use: the command tables and the textures, bytes
#define BENCH_SUM_HEAP		3		// high work RAM not free after it (mm_stats through libmeter), bytes
#define BENCH_SUM_LWRAM		4		// low work RAM not free, bytes
#define BENCH_SUM_WORDS		8
// Then the rows: for each pass and scene BENCH_FRAMES rows of BENCH_ROW_WORDS words.
#define BENCH_W_ROWS		(BENCH_W_SUMS + (BENCH_PASSES * BENCH_SCENES * BENCH_SUM_WORDS))
#define BENCH_ROW_WORDS		8
// A drawn frame's row. The master's draw is the scene's own drawing: libmic3d's calls, and the texture cache and its
// copies in the texture scene. Its work is its whole time from one change of frame buffers to the next but the waits
// (libmeter's work), so it has the end of one frame and the start of the next one.
#define BENCH_ROW_MASTER	0
#define BENCH_ROW_WORK		1
#define BENCH_ROW_SLAVE		2
#define BENCH_ROW_VDP1		3		// BENCH_VDP1_MARK_SHIFT up, libmeter's mark; the ticks under it
#define BENCH_ROW_FIELDS	4
#define BENCH_ROW_COMMANDS	5		// the commands libmic3d sent: the polygons drawn
#define BENCH_ROW_FACES		6		// the faces of the meshes it was given: the polygons sent
#define BENCH_ROW_UPLOADED	7		// bytes of textures copied to VDP1 VRAM
#define BENCH_VDP1_MARK_SHIFT	28
#define BENCH_VDP1_TICKS_MASK	0x0FFFFFFFUL
#define BENCH_VDP1_MARK_EXACT	2		// PERF_METER_EXACT, a time libmeter is sure of
// A file's row, the first BENCH_LOAD_FILES of the load scene's.
#define BENCH_LOAD_TICKS	0		// fs_load()'s whole time: the drive, the read and the unpacking
#define BENCH_LOAD_FIELDS	1
#define BENCH_LOAD_BYTES	2		// what it unpacked to
#define BENCH_LOAD_STATUS	3		// fs_load_status_t
#define BENCH_LOAD_HASH		4

// The hash of a file and of the program: each longword mixed in with a turn and a product (FNV's prime), a cheap one.
#define BENCH_HASH_START	0x811C9DC5UL
#define BENCH_HASH_PRIME	0x01000193UL
#define BENCH_HASH_TURN		5

#endif /* !BENCH_H */
