/**
 *    Name:         demo3d.h
 *    Description:  Every value the 3D tech demo (#666) uses, one #define a value, so main.c and demo3d.py read the
 *                  same ones: the projection, the depth cue, the lights, the camera's path, where each model stands,
 *                  the readout and the record demo3d.py reads from VDP2 VRAM. Lengths are whole units of libmic3d's
 *                  world (fix16 1.0), the units make_models.py writes the models in; angles are angle_t steps,
 *                  65536 a turn; times are fields (V-blanks).
 *    Version:      0.1.5
 *    Created:      17-12-2026
 *    Modified:     18-12-2026 (0.1.5: DEMO_RING_HEIGHT, the rings over the ground, #893; 0.1.4: DEMO_STANDING_SORT, the obelisks and rings by their nearest corner, #893; 0.1.3: #871's means' rows merged with DEMO_VDP1_INTERVAL, #889; 0.1.2: the means' row
 *                  over a whole turn, DEMO_PATH_TURN and the run's words; 0.1.1: the means' row and its record words,
 *                  #871; 0.1.1 on #889's branch: DEMO_VDP1_INTERVAL)
 *    Author:       Sebastian Toyos
 */

#ifndef DEMO3D_H
#define DEMO3D_H

// The projection. A 60-degree field of view (0x2AAB steps) at 352 dots puts the eye 176 / tan(30 degrees) = 305
// units from the screen; libmic3d's far plane is that distance times 2^level (render.c's _far_update, level 3 its
// largest), 2438 units, which takes in the whole ground (2400 across, make_models.py). Its near plane is that distance
// over 2^(level + 1) (_near_update): level 7 puts it at 1.2 units, so the rings the camera flies through are cut, not
// dropped, as they pass it.
#define DEMO_FOV_ANGLE		0x2AAB
#define DEMO_NEAR_LEVEL		7
#define DEMO_FAR_LEVEL		3
// The sort lists, a power of two (render_sort_depth_set): 512 over 2438 units is under 5 units a list, finer than
// the smallest model (the crystal, 44 units tall), so two faces of one model rarely share a list.
#define DEMO_SORT_LIST_COUNT	512

// The VDP1's interval (vdp1_sync_interval_set): the variable one with no cap, -1, libgame2d's. Janus's default, 0, is
// the VDP1's 1-cycle mode, where the drawing starts again at every change of frame buffers, every field (PTMR 10B,
// ST-013-R3 4.3, p. 44), the VDP1 fetching the command tables from VRAM as it draws (4.6, p. 53), and libmic3d's
// render_end sends the next frame's list as soon as it is made: a list sent while the VDP1 draws the last one is drawn
// half one and half the other, faces gone, drawn twice or out of place for a field (#889; on the native, 225 blocks
// of 8x8 dots in one field of the flight). With -1 the drawing starts once a list, when vdp1_sync_render writes PTMR
// 01B, the change comes at the first VBLANK-IN after it ended, and vdp1_sync_wait returns after the change, so the
// next list goes to a VDP1 that draws nothing.
#define DEMO_VDP1_INTERVAL	(-1)

// VDP1 VRAM: Janus's default Gouraud partition (vdp1/vram.h), which libmic3d writes CMDGRDA from even for a face
// with no Gouraud shading (the viewer sample sets it and leaves it empty), and the depth cue's tables at the start of
// the default texture partition: the models have no textures, so nothing else is there (face_shade's test puts its
// cue tables there too).
#define DEMO_GST_VRAM		0x7BFE0
#define DEMO_CUE_VRAM		0x10000

// The depth cue (#574, render_depth_cue_set): DEMO_CUE_COUNT Gouraud tables spread evenly from DEMO_CUE_NEAR to
// DEMO_CUE_FAR in front of the eye. Table k's four entries are each 16 less k * DEMO_CUE_FADE_c / (count - 1) in
// channel c, rounded toward zero: 16 leaves a colour as it is and less darkens it by 16 less the entry (VDP1 User's
// Manual ST-013-R3, Gouraud Shading Processing, p. 64, Table 5.3), so the nearest faces keep their lit colour and
// the farthest lose DEMO_CUE_FADE_c in each channel, red and green more than blue, toward the night sky's blue.
#define DEMO_CUE_COUNT		16
#define DEMO_CUE_NEAR		350
#define DEMO_CUE_FAR		2300
#define DEMO_CUE_ENTRY_NEUTRAL	16
#define DEMO_CUE_FADE_R		15
#define DEMO_CUE_FADE_G		14
#define DEMO_CUE_FADE_B		9

// The lights (light_dir_set, light_color_set): the direction each one travels in world space, in thousandths,
// made a unit vector by fix16_vec3_normalize before it is set (light_dir_set takes it as given), and its colour in 5
// bits a channel. Flat lighting (RENDER_FLAGS_FLAT_LIGHTING, mic3d.h) adds each lit channel's sum less 16 to a
// face's colour: the moon, high and white, lights the tops and the faces turned to it; the fill, low and blue, keeps
// the faces turned away from the moon from going black.
#define DEMO_MOON_DIR_X		400
#define DEMO_MOON_DIR_Y		(-800)
#define DEMO_MOON_DIR_Z		450
#define DEMO_MOON_R		24
#define DEMO_MOON_G		23
#define DEMO_MOON_B		21
#define DEMO_FILL_DIR_X		(-500)
#define DEMO_FILL_DIR_Y		(-300)
#define DEMO_FILL_DIR_Z		(-810)
#define DEMO_FILL_R		6
#define DEMO_FILL_G		7
#define DEMO_FILL_B		12
// The light directions' unit: a thousandth.
#define DEMO_DIR_UNIT		1000

// The camera's path: a circle of DEMO_PATH_RADIUS about the ground's centre (make_models.py's PATH_RADIUS, where its
// valley is flat), at DEMO_PATH_HEIGHT and rising and falling by DEMO_PATH_BOB DEMO_PATH_WAVES times a turn. It moves
// DEMO_PATH_STEP steps a field, one turn in 65536 / 28 = 2341 fields (39 s at 60 Hz), and looks at the point
// DEMO_PATH_LOOK steps ahead on the same circle, DEMO_PATH_LOOK_DROP below its own height so the ground is in view.
#define DEMO_PATH_RADIUS	700
#define DEMO_PATH_HEIGHT	70
#define DEMO_PATH_BOB		18
#define DEMO_PATH_WAVES		3
#define DEMO_PATH_STEP		28
// A turn of the path in angle_t steps (65536 a turn, above).
#define DEMO_PATH_TURN		65536
#define DEMO_PATH_LOOK		0x0C00
#define DEMO_PATH_LOOK_DROP	22
// Where the path starts: a slot (below) before the first ring, between the last pair of obelisks, so the title's
// still picture has the ring ahead instead of filling the screen.
#define DEMO_PATH_START		(-0x1000)
// libmic3d's screen Y goes down, so the up vector it is given points down the world's Y for +Y to be drawn up (the
// viewer sample's view.h).
#define DEMO_UP_Y		(-1)

// The models' places. The path's circle is cut in DEMO_SLOTS slots: the even ones have a ring on the path, standing
// across it, the odd ones a pair of obelisks DEMO_OBELISK_SPREAD inside and outside it (in the flat valley, so their
// feet are on the ground at y = 0).
#define DEMO_SLOTS		16
#define DEMO_RINGS		(DEMO_SLOTS / 2)
#define DEMO_OBELISKS		DEMO_SLOTS
#define DEMO_OBELISK_SPREAD	75
// The rings turn about their own axis, the path's direction, DEMO_RING_SPIN steps a field, each one
// DEMO_RING_PHASE further on than the one before. Their centres are DEMO_RING_HEIGHT over the valley: a ring reaches 79
// units from its centre (make_models.py's RING_MAJOR_RADIUS 70 and RING_MINOR_RADIUS 9), so its lowest point is 11 over
// the ground. At DEMO_PATH_HEIGHT, 70, it went 9 units into the valley, and a face that crosses another can't be sorted
// right by one depth: the lowest segment and the valley face took turns in front, a ring's foot flickering on the
// native's fields 1652, 2141, 2181 and 2225 with the obelisks' sort below (#893; the console's J-889 run, "one
// ring flickers"). The camera, DEMO_PATH_HEIGHT and DEMO_PATH_BOB, passes 2 to 38 under the centre, inside the ring's
// 61-unit hole.
#define DEMO_RING_SPIN		160
#define DEMO_RING_PHASE		0x1000
#define DEMO_RING_HEIGHT	90
// How the obelisks' and the rings' faces are sorted (mic3d/types.h's sort_type_t): by their nearest corner. libmic3d
// draws a frame's faces far to near by one depth each, and satasset gives every face its centre's (the mean of
// corners A and C). An obelisk's side, 220 units high, and the flat valley's face in front of its foot, 100 wide, then
// cross in depth, and frame to frame either can come first: the ground covered the foot in one frame and not the next
// (#893; the console's T-889 and J-889 runs, the obelisk on the right). A ring's lowest segment, 11 units over the
// valley (DEMO_RING_HEIGHT), swapped with the valley face under it the same way. By its nearest corner a standing face
// sorts in front of the ground it stands on, the whole foot shown. The pyramids and the crystals keep the centre: the pyramids stand on the hills, which must still cover
// what is behind them, and the crystals float over them. The ground keeps it too: by its farthest corner a hill's big
// face went behind a far ring and the ring showed through it (#893's measurements, README.md).
#define DEMO_STANDING_SORT	SORT_TYPE_MIN
// The pyramids: DEMO_PYRAMIDS_OUT outside the path at DEMO_PYRAMID_OUT_RADIUS and DEMO_PYRAMIDS_IN inside it at
// DEMO_PYRAMID_IN_RADIUS, evenly round, the inner ones turned DEMO_PYRAMID_IN_PHASE from the outer; their feet are at
// y = 0 and the hills cover what is under the ground there.
#define DEMO_PYRAMIDS_OUT	4
#define DEMO_PYRAMID_OUT_RADIUS	1020
#define DEMO_PYRAMIDS_IN	3
#define DEMO_PYRAMID_IN_RADIUS	330
#define DEMO_PYRAMID_IN_PHASE	0x1555
#define DEMO_PYRAMIDS		(DEMO_PYRAMIDS_OUT + DEMO_PYRAMIDS_IN)
// The crystals float over the hills inside the path, DEMO_CRYSTAL_RADIUS from the centre at DEMO_CRYSTAL_HEIGHT,
// turning about Y DEMO_CRYSTAL_SPIN steps a field and rising and falling DEMO_CRYSTAL_BOB units DEMO_CRYSTAL_BOB_STEP
// steps a field.
#define DEMO_CRYSTALS		6
#define DEMO_CRYSTAL_RADIUS	470
#define DEMO_CRYSTAL_HEIGHT	250
#define DEMO_CRYSTAL_SPIN	300
#define DEMO_CRYSTAL_BOB	14
#define DEMO_CRYSTAL_BOB_STEP	400
// The ground's sixteen tiles (make_models.py's ground00 to ground33) and the meshes that may be drawn a frame.
#define DEMO_GROUND_TILES	16
#define DEMO_MESHES		(DEMO_GROUND_TILES + DEMO_RINGS + DEMO_OBELISKS + DEMO_PYRAMIDS + DEMO_CRYSTALS)

// The cull (main.c's _model_seen): a model whose sphere is wholly behind DEMO_CULL_NEAR units, past DEMO_CULL_FAR
// (libmic3d's far plane, 2438 units at DEMO_FOV_ANGLE and DEMO_FAR_LEVEL, above, rounded up) or outside a side of
// the view is not drawn. The sides are tested at the horizontal half-angle, 30 degrees, for both axes: the vertical
// one is narrower (224 lines against 352 dots), so the test keeps more than it must and never less. DEMO_CULL_TAN is
// tan 30 degrees and DEMO_CULL_SEC 1 / cos 30 degrees in fix16, rounded up; DEMO_CULL_SLACK a unit on each
// radius for fix16_vec3_length's rounding, far more than it needs.
#define DEMO_CULL_NEAR		1
#define DEMO_CULL_FAR		2440
#define DEMO_CULL_TAN		37838
#define DEMO_CULL_SEC		75675
#define DEMO_CULL_SLACK		1

// The cull's control discs (CMakeLists.txt's demo3d_frames): the flight's frames they count, then keep drawing the
// last. 120 frames at 4 fields a frame is 8 s of flight, past the first ring and pyramid.
#define DEMO_CONTROL_FRAMES	120

// Split (A not pressed): the meshes of DEMO_SPLIT_POINTS points or more go to both SH-2s, the rest to the master:
// the ground's tiles (49) and the ring (48), not the obelisk (9), the pyramid (5) or the crystal (6). decisions.md's
// sweep of the hand-off on the native (#115): from 36 points split pays, lit and unlit; under 16 it costs.
#define DEMO_SPLIT_POINTS	36

// The command lists' check (#871, CMakeLists.txt's demo3d_lists discs, demo3d.py --lists): each counted frame's
// command tables in VDP1 VRAM hashed, from the first table to the frame's last command: libmic3d's
// DEMO_LIST_FIXED_TABLES tables before the commands (render.c's ORDER_INDEX: the system clip, the local coordinates,
// the clear polygon and the end), then one a command, each DEMO_CMDT_BYTES apart (ST-013-R3 §3.3, Figure 3.2: a
// command table's boundary is 20H bytes). FNV-1a, 32 bits, as tests/cdda's and mic3d's dual.h. The hashes follow
// the record, from word DEMO_LIST_HASHES_WORD, one a frame for DEMO_CONTROL_FRAMES frames.
#define DEMO_LIST_FIXED_TABLES	4
#define DEMO_CMDT_BYTES		32
#define DEMO_FNV_OFFSET		0x811C9DC5UL
#define DEMO_FNV_PRIME		0x01000193UL

// The start: the camera holds still at the path's start for DEMO_HOLD_FIELDS (8 s at 60 Hz) under the title, or
// until Start, and the clock that moves everything starts then. So the frame janus check reads (check/expected.json,
// in the hold) is the same picture whatever the frame rate, and the readout shows only what doesn't depend on it.
#define DEMO_HOLD_FIELDS	480

// The readout: the frame rate over a window of DEMO_WINDOW_FIELDS (a second at 60 Hz), in tenths, and the polygons
// the last frame gave the VDP1 (render_cmdt_count_get), on two rows at the screen's top left, a cell in from its
// edges, which a TV's overscan can hide. Its cells are solid in DEMO_TEXT_BACK (dbgio_vdp2_background_set), so the
// yellow text reads over the lit faces as well as over the sky; the title's rows under it, centred.
#define DEMO_WINDOW_FIELDS	60
#define DEMO_TEXT_ROW		2
// The means' row, under the readout (#871): the render's time a frame on the master and on the slave, in
// microseconds, the mean over the camera's last whole turn of the path (DEMO_PATH_TURN steps, about 2341 fields),
// from the path's start, and the frames it took. A frame's time swings 15-20 ms on the console, and a second's mean
// up to 14 % along the path (the console's run of 18-12-2026), so neither one frame (libmeter's rows) nor one second
// can compare the CPUs' two ways; the same whole path can. A drops the turn under way and starts at the next path's
// start. It is printed from the hold's end on, so the hold's picture (janus check's frame) has the rows it had.
#define DEMO_MEAN_ROW		3
#define DEMO_TEXT_COL		2
#define DEMO_TEXT_BACK_R	1
#define DEMO_TEXT_BACK_G	1
#define DEMO_TEXT_BACK_B	4
#define DEMO_TITLE_ROW		12
#define DEMO_TITLE_COL		12
#define DEMO_TITLE_LINE2_ROW	14
#define DEMO_TITLE_LINE2_COL	7
#define DEMO_TITLE_LINE3_ROW	16
#define DEMO_TITLE_LINE3_COL	6
// libmeter's rows (perf_meter.h), shown and hidden with Y, from the row under the readout.
#define DEMO_METER_BUTTON	INPUT_Y
#define DEMO_METER_ROW		4

// The back screen: one colour a line (vdp2_scrn_back_buffer_set), the night sky from DEMO_SKY_TOP at the top line
// to DEMO_SKY_HORIZON at line DEMO_SKY_HORIZON_LINE and that colour below, 5 bits a channel. The table is in bank B0,
// away from dbgio's B1 (dbgio.h's DBGIO_VDP2_DEFAULT_BANK).
#define DEMO_SCREEN_LINES	224
#define DEMO_SKY_BANK		2
#define DEMO_SKY_OFFSET		0x1C000
#define DEMO_SKY_TOP_R		1
#define DEMO_SKY_TOP_G		1
#define DEMO_SKY_TOP_B		5
#define DEMO_SKY_HORIZON_R	5
#define DEMO_SKY_HORIZON_G	7
#define DEMO_SKY_HORIZON_B	13
#define DEMO_SKY_HORIZON_LINE	120

// The sprite priority: libmic3d's polygons are RGB sprite dots, which take sprite register 0's priority (PRISA
// S0PRIN, ST-058-R2 p. 209); 6 is above the back screen and below dbgio's text plane at 7 (dbgio's vdp2.c).
#define DEMO_SPRITE_PRIORITY	6

// The record demo3d.py reads from the dump's VDP2 VRAM: 32-bit words from DEMO_RECORD_OFFSET in bank
// DEMO_RECORD_BANK. DEMO_W_MAGIC is DEMO_RECORD_MAGIC once the first frame is drawn, DEMO_W_RATE the refresh rate
// (vdp2_tvmd_refresh_rate_get) and DEMO_W_HOLD_POLYS the polygons of the hold's still picture. The rest add up from
// the end of the hold: frames drawn and fields passed, the polygons of every frame (their sum, least and most), and
// the master's and the slave's time for libmic3d's work in microseconds (cpu/perf.h), summed: a frame drawn with
// both SH-2s counts in the split words, one with the master alone in the alone words. The means' row (DEMO_MEAN_ROW)
// leaves its sums there too: DEMO_W_MEAN_* those of the turn it shows now (the turn, from 1, its frames, the master's
// and the slave's microseconds), DEMO_W_SHOWN_* those of every turn it has shown, added up, and DEMO_W_RUN_* the
// run's sums above when it showed the last one (frames, the master's both ways, the slave's), so demo3d.py checks the
// row against what it shows and the turns against the run's sums on the same frames.
#define DEMO_RECORD_BANK	2
#define DEMO_RECORD_OFFSET	0x1E000
#define DEMO_RECORD_MAGIC	0x44334430UL	/* "D3D0" */
#define DEMO_W_MAGIC		0
#define DEMO_W_RATE		1
#define DEMO_W_HOLD_POLYS	2
#define DEMO_W_FRAMES		3
#define DEMO_W_FIELDS		4
#define DEMO_W_POLYS_SUM	5
#define DEMO_W_POLYS_MIN	6
#define DEMO_W_POLYS_MAX	7
#define DEMO_W_SPLIT_FRAMES	8
#define DEMO_W_SPLIT_MASTER_US	9
#define DEMO_W_SPLIT_SLAVE_US	10
#define DEMO_W_ALONE_FRAMES	11
#define DEMO_W_ALONE_MASTER_US	12
#define DEMO_W_MEAN_LOOP	13
#define DEMO_W_MEAN_FRAMES	14
#define DEMO_W_MEAN_MASTER_US	15
#define DEMO_W_MEAN_SLAVE_US	16
#define DEMO_W_SHOWN_FRAMES	17
#define DEMO_W_SHOWN_MASTER_US	18
#define DEMO_W_SHOWN_SLAVE_US	19
#define DEMO_W_RUN_FRAMES	20
#define DEMO_W_RUN_MASTER_US	21
#define DEMO_W_RUN_SLAVE_US	22
#define DEMO_RECORD_WORDS	23
#define DEMO_LIST_HASHES_WORD	23	/* DEMO_RECORD_WORDS: demo3d.py reads integers only */

#endif /* !DEMO3D_H */
