# Name:         CMakeLists.txt
# Description:  libmic3d's test (#109): main.c draws scene.h with libmic3d, one disc for each frame of
#               scene.h's scene_frames, and mic3d.py checks the command list each leaves in VDP1 VRAM, and
#               its frame, against its own projection of scene.h. The lit discs (#110) light the scene, one
#               for each row of scene.h's scene_light_cases. The near discs (#112) add a floor cut by the near
#               plane, one for each row of scene_near_cases, the last (#142) a floor in front past the VDP1's
#               coordinates. The gst_wait discs (#113) are gst_put_wait's test, gst_wait.c, before any
#               gst_put and after one. The pool discs (#144) light the scene with
#               a pool of Gouraud tables one short of what it needs, exactly what it needs, and (#148) with no
#               light_gst_set call at all, one for each row of scene_pool_cases. The field of view discs (#137) draw
#               the scene at other angles than 90 degrees, one for each row of scene_fov_cases. The turn discs
#               (#143) add an unlit Gouraud face that libmic3d turns, or not, one for each row of
#               scene_turn_cases. The orthographic discs (#145) draw the near floor alone with the orthographic
#               camera, one for each row of scene_ortho_cases. The command discs (#312) insert a Gouraud polygon of
#               the program's own with render_cmdt_insert, which turns it, or not, one for each row of
#               scene_cmdt_cases. mic3d_insert (#335) inserts the commands of insert.h with it, with and without
#               four vertices. The subdivision discs (#147) draw subdivide.h's floor, whole or as pieces of its
#               character. The command table limit discs (#372) insert as many commands as the program's region
#               holds, or one more. The pieces' limit discs (#375) ask for more columns of pieces than libmic3d
#               draws, or the most it does. The mode discs (#111) draw the scene in every display mode, and their
#               controls ask for what libmic3d must refuse. Every disc of main.c (of the mode discs, six; none of the
#               controls), the subdivision discs and mic3d_insert have a split
#               twin (#115, #375), which draws the same with each mesh's points split between the master and the
#               slave; dual.c draws dual.h's grids both ways and measures them, and mic3d_dual_stale is its
#               control. The slave's part of a mesh is a job of Janus's job system (#49), so the control leaves
#               out the job system's purge. mic3d_dual_costs times the split's hand-off (#328), and its control
#               pads the slave's jobs. The points discs (#396) mark each point of a mesh with
#               render_point_xform and render_points_xform, with both cameras and with dots that aren't square, and
#               their control negates the marks' y. The face shade discs (#574) draw faces lit flat and depth
#               cued, and their two controls a copy of libmic3d's shade.c with one line changed. The cue colour discs
#               (#1141) cue faces from a table of colours, the three ways. The cue mode discs (#1237) draw faces of
#               every mode with the Gouraud cue and without it, and their control's cue takes them all. The cull discs
#               (#870) draw meshes at random round the view with libmic3d's cull of a whole mesh and without it. The
#               level discs (#705) take a model of three meshes away from the camera and back, and the hide discs
#               (#702) put occluders and portals before meshes at random. The last ones draw what satasset does to a
#               model: textures of 16 and 256 colours, fewer commands, its light, lamps that change, its levels of detail and
#               its frames (#1047); and
#               the point discs (#958) light meshes with libmic3d's point lights. The runs discs (#1145) draw runs.h's
#               runs of commands at one depth, and their control gives them in the other order. The instance discs
#               (#1156) draw a list with animated models and fixed lists in it with render_meshes_post and
#               render_meshes_xform and compare it with the four calls' own.
# Version:      0.35.0
# Created:      21-11-2026
# Modified:     31-12-2026 (0.35.0: mic3d_textures' sweep and its order control, #1264),
#               30-12-2026 (0.34.0: mic3d_cue_modes, the faces the depth cue leaves alone, #1237),
#               29-12-2026 (0.33.0: mic3d_lookat, camera_lookat alone, #1170),
#               29-12-2026 (0.32.0: mic3d_instances, animated models and fixed lists in a list, #1156),
#               28-12-2026 (0.31.0: mic3d_cue_colors, the depth cue from a table of colours, #1141),
#               29-12-2026 (0.30.0: mic3d_runs, runs of the program's commands at one depth, #1145),
#               26-12-2026 (0.29.0: mic3d_frames, a model animated by its points, #1047),
#               24-12-2026 (0.28.0: the point lights, #958),
#               24-12-2026 (0.27.0: a portal's faces, mic3d_portal, #1016),
#               24-12-2026 (0.26.0: the pieces libmic3d picks, mic3d_subdivide_auto and mic3d_room, #959),
#               24-12-2026 (0.25.1: mic3d_dual_cut and _pieces are shared, #1014),
#               24-12-2026 (0.25.0: the texture set's discs, #700),
#               24-12-2026 (0.24.0: mic3d_dual_costs_points, #1003),
#               24-12-2026 (0.23.0: the levels of detail satasset makes, #1015),
#               24-12-2026 (0.22.0: the deferred faces' discs, #884),
#               24-12-2026 (0.21.0: the hide discs, #702),
#               24-12-2026 (0.20.0: the baked lamps that change, #1010),
#               24-12-2026 (0.19.1: mic3d_dual_costs_pad's pad starts when the master waits, #600),
#               24-12-2026 (0.19.0: the textures' colour modes, #704, a model in fewer commands, #699, and one with
#               its light, #957),
#               24-12-2026 (0.18.0: the level discs, #705),
#               24-12-2026 (0.17.0: the cull discs, #870),
#               18-12-2026 (0.16.1: mic3d_dual_stale splits the points alone, #871)
# Author:       Sebastian Toyos

# MIC3D_FRAME_INDEX picks the row of scene_frames the disc holds; mic3d.py --frame-index takes the same.
foreach(_index IN ITEMS 0 1 2)
	saturn_add_disc(mic3d_f${_index}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_f${_index} PRIVATE MIC3D_FRAME_INDEX=${_index})
endforeach()

# The camera from camera_lookat alone (#1170), of the second frame: mic3d.py checks it as mic3d_f1. The control puts the
# position itself in the matrix's translation, as camera_lookat left it, and mic3d.py must fail on it.
foreach(_way IN ITEMS 1 2)
	set(_name mic3d_lookat)
	if(_way EQUAL 2)
		set(_name mic3d_lookat_control)
	endif()
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(${_name} PRIVATE MIC3D_FRAME_INDEX=1 MIC3D_LOOKAT_ALONE=${_way})
endforeach()

# MIC3D_LIGHT_CASE picks the row of scene_light_cases the disc lights the scene with; mic3d.py
# --light-case takes the same. The frame is scene.h's SCENE_LIGHT_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4)
	saturn_add_disc(mic3d_light${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_light${_case} PRIVATE MIC3D_LIGHT_CASE=${_case})
endforeach()

# MIC3D_NEAR_CASE picks the row of scene_near_cases (#112): the scene and the near floor at the row's z and
# (#142) x, lit by the row's light case or by none; mic3d.py --near-case takes the same. The frame is scene.h's
# SCENE_NEAR_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4 5 6)
	saturn_add_disc(mic3d_near${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_near${_case} PRIVATE MIC3D_NEAR_CASE=${_case})
endforeach()

# gst_put_wait's test (#113): GST_WAIT_CASE picks gst_wait.h's case, before any gst_put (it must return) or
# after one from low work RAM (it must wait on CPU DMAC channel 0); gst_wait.py --case takes the same.
foreach(_case IN ITEMS 0 1)
	saturn_add_disc(mic3d_gst_wait${_case}
		SOURCES gst_wait.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_gst_wait${_case} PRIVATE GST_WAIT_CASE=${_case})
endforeach()

# MIC3D_POOL_CASE picks the row of scene_pool_cases (#144): the light case and the size of the pool of
# Gouraud tables light_gst_set is handed, or SCENE_POOL_UNSET for no light_gst_set call (#148); mic3d.py
# --pool-case takes the same. The frame is scene.h's SCENE_LIGHT_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2)
	saturn_add_disc(mic3d_pool${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_pool${_case} PRIVATE MIC3D_POOL_CASE=${_case})
endforeach()

# MIC3D_FOV_CASE picks the row of scene_fov_cases (#137): the scene drawn with the row's field of view and far
# level; mic3d.py --fov-case takes the same. The frame is scene.h's SCENE_FOV_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2)
	saturn_add_disc(mic3d_fov${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_fov${_case} PRIVATE MIC3D_FOV_CASE=${_case})
endforeach()

# MIC3D_TURN_CASE picks the row of scene_turn_cases (#143): the scene and the turn face at the row's place, where
# libmic3d turns it or (the controls) does not; mic3d.py --turn-case takes the same. The frame is scene.h's
# SCENE_TURN_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4)
	saturn_add_disc(mic3d_turn${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_turn${_case} PRIVATE MIC3D_TURN_CASE=${_case})
endforeach()

# MIC3D_ORTHO_CASE picks the row of scene_ortho_cases (#145): the near floor alone, drawn with the orthographic
# camera at the row's scale, z, y and x; mic3d.py --ortho-case takes the same. The frame is scene.h's
# SCENE_NEAR_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4)
	saturn_add_disc(mic3d_ortho${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_ortho${_case} PRIVATE MIC3D_ORTHO_CASE=${_case})
endforeach()

# MIC3D_CMDT_CASE picks the row of scene_cmdt_cases (#312): the scene, then the program's Gouraud polygon at the
# row's corners, inserted with render_cmdt_insert, which turns it or (the controls) does not; mic3d.py --cmdt-case
# takes the same. The frame is scene.h's SCENE_TURN_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4)
	saturn_add_disc(mic3d_cmdt${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_cmdt${_case} PRIVATE MIC3D_CMDT_CASE=${_case})
endforeach()

# MIC3D_MODE_CASE picks the row of scene_mode_cases (#111): the scene and a near floor drawn in that display mode.
# With MIC3D_MODE_ORTHO the floor alone, with the orthographic camera, in scene_mode_ortho_modes's modes. modes.py
# runs and checks them all, with the controls.
foreach(_case RANGE 63)
	saturn_add_disc(mic3d_mode${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D MODE"
	)
	target_compile_definitions(mic3d_mode${_case} PRIVATE MIC3D_MODE_CASE=${_case})
endforeach()
foreach(_case IN ITEMS 0 2 3 5 6 8 9 11 12 15 18 21 26 34 36 43 45 52 61)
	saturn_add_disc(mic3d_mode_ortho${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D MODE"
	)
	target_compile_definitions(mic3d_mode_ortho${_case} PRIVATE MIC3D_MODE_CASE=${_case} MIC3D_MODE_ORTHO=1)
endforeach()

# The mode set after some frames in another (#111): scene.h's SCENE_MODE_LATE, from SCENE_MODE_LATE_FIRST.
saturn_add_disc(mic3d_mode_late
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D MODE"
)
target_compile_definitions(mic3d_mode_late PRIVATE MIC3D_MODE_CASE=8 MIC3D_MODE_LATE=1)

# The modes' controls (#111): what libmic3d must refuse, scene.h's SCENE_MODE_CONTROL_*, each in its mode there.
foreach(_control IN ITEMS "1 12" "2 12" "3 12" "4 12" "5 12" "6 26" "7 6")
	separate_arguments(_control)
	list(GET _control 0 _number)
	list(GET _control 1 _case)
	saturn_add_disc(mic3d_mode_control${_number}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D MODE"
	)
	target_compile_definitions(mic3d_mode_control${_number} PRIVATE MIC3D_MODE_CASE=${_case}
		MIC3D_MODE_CONTROL=${_number})
endforeach()

# For the console (#111, #381): clear_rows.c shows whether a row keeps the frame before, in each mode of an NTSC TV.
foreach(_case RANGE 23)
	saturn_add_disc(mic3d_clear_rows${_case}
		SOURCES clear_rows.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D CLEAR"
	)
	target_compile_definitions(mic3d_clear_rows${_case} PRIVATE MIC3D_MODE_CASE=${_case})
endforeach()

# Its probes for the console (#381): with no clear polygon, where the VDP1's V-blank erase stops (the manual's figures
# give row 179 at 320x224, 175 at 352x224, 171 with single-density interlace as libmic3d takes it, 103 at 352x240);
# and with the polygon's ECD and SPD off (libmic3d's has them on). clear_probe.py checks what each leaves in the polygon's table.
foreach(_case 0 6 7 9)
	saturn_add_disc(mic3d_clear_erase${_case}
		SOURCES clear_rows.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D ERASE"
	)
	target_compile_definitions(mic3d_clear_erase${_case} PRIVATE MIC3D_MODE_CASE=${_case} CLEAR_PROBE_ERASE_ONLY)
endforeach()
saturn_add_disc(mic3d_clear_nospd6
	SOURCES clear_rows.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D NOSPD"
)
target_compile_definitions(mic3d_clear_nospd6 PRIVATE MIC3D_MODE_CASE=6 CLEAR_PROBE_ECD_SPD_OFF)

# render_cmdt_insert's commands (#335): insert.c inserts insert.h's normal sprites, scaled sprites and lines, which
# don't have four vertices, and as the controls the commands that do; insert.py checks them.
saturn_add_disc(mic3d_insert
	SOURCES insert.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D"
)

# render_point_xform and render_points_xform (#396): MIC3D_POINTS_CASE picks the row of points.h's
# scene_points_cases, the camera and the display mode; points.c marks each point of its mesh with both functions,
# and points.py checks each mark is on the mesh's vertex. mic3d_points_control negates the marks' y, as a y of the
# wrong sign leaves them, and must fail.
foreach(_case IN ITEMS 0 1 2 3)
	saturn_add_disc(mic3d_points${_case}
		SOURCES points.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_points${_case} PRIVATE MIC3D_POINTS_CASE=${_case})
endforeach()
saturn_add_disc(mic3d_points_control
	SOURCES points.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D"
)
target_compile_definitions(mic3d_points_control PRIVATE MIC3D_POINTS_CASE=0 MIC3D_POINTS_CONTROL=1)

# The command table limit (#372): TABLE_LIMIT_CASE picks the row of table_limit.h's scene_limit_cases, the tables in
# the program's region and the commands it inserts, the most that fit or one more, which must stop libmic3d;
# table_limit.py runs and checks them all.
foreach(_case IN ITEMS 0 1 2 3 4 5 6 7)
	saturn_add_disc(mic3d_table_limit${_case}
		SOURCES table_limit.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_table_limit${_case} PRIVATE TABLE_LIMIT_CASE=${_case})
endforeach()

# MIC3D_SUBDIVIDE_CASE picks the row of subdivide.h's scene_subdivide_cases (#147): a textured floor under the
# camera drawn whole or as pieces of its character; subdivide.py runs and checks them all.
foreach(_case IN ITEMS 0 1 2 3 4 5 6 7 8 9 10 11)
	saturn_add_disc(mic3d_subdivide${_case}
		SOURCES subdivide.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_subdivide${_case} PRIVATE MIC3D_SUBDIVIDE_CASE=${_case})
endforeach()

# MIC3D_SUBDIVIDE_AUTO_CASE picks the row of scene_subdivide_auto_cases (#959): the same floor with the pieces libmic3d
# picks, their copies in liblayer2d's texture cache; subdivide.py --auto runs and checks them all, and their twins.
foreach(_case IN ITEMS 0 1 2 3 4 5 6 7 8 9)
	foreach(_split IN ITEMS "" _split)
		saturn_add_disc(mic3d_subdivide_auto${_case}${_split}
			SOURCES subdivide.c
			LIBRARIES mic3d layer2d
			IP_TITLE "SATURN-FULLSET MIC3D"
		)
		target_compile_definitions(mic3d_subdivide_auto${_case}${_split} PRIVATE MIC3D_SUBDIVIDE_AUTO_CASE=${_case})
	endforeach()
	target_compile_definitions(mic3d_subdivide_auto${_case}_split PRIVATE MIC3D_SPLIT=1)
endforeach()

# The pieces' limit discs (#375): MIC3D_PIECES_LIMIT_CASE picks the row of subdivide.h's scene_pieces_limit_cases,
# slot 0's columns of pieces, by hand or made, past what libmic3d draws or at the most it does; pieces_limit.py
# runs and checks them all.
foreach(_case IN ITEMS 0 1 2 3)
	saturn_add_disc(mic3d_pieces_limit${_case}
		SOURCES subdivide.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_pieces_limit${_case} PRIVATE MIC3D_PIECES_LIMIT_CASE=${_case})
endforeach()

# The split twins (#115): every disc of main.c, subdivide.c's subdivision discs and insert.c (#375), again with
# MIC3D_SPLIT, each mesh's points split between the master and the slave. A twin must leave the command list, the
# Gouraud tables and the frame of its master-only disc byte for byte (split.py), and pass the same mic3d.py run.
foreach(_disc IN ITEMS mic3d_f0 mic3d_f1 mic3d_f2 mic3d_light0 mic3d_light1 mic3d_light2 mic3d_light3 mic3d_light4
		mic3d_near0 mic3d_near1 mic3d_near2 mic3d_near3 mic3d_near4 mic3d_near5 mic3d_near6 mic3d_pool0
		mic3d_pool1 mic3d_pool2 mic3d_fov0 mic3d_fov1 mic3d_fov2 mic3d_turn0 mic3d_turn1 mic3d_turn2 mic3d_turn3
		mic3d_turn4 mic3d_ortho0 mic3d_ortho1 mic3d_ortho2 mic3d_ortho3 mic3d_ortho4 mic3d_cmdt0 mic3d_cmdt1
		mic3d_cmdt2 mic3d_cmdt3 mic3d_cmdt4 mic3d_insert mic3d_subdivide0 mic3d_subdivide1 mic3d_subdivide2
		mic3d_subdivide3 mic3d_subdivide4 mic3d_subdivide5 mic3d_subdivide6 mic3d_subdivide7 mic3d_subdivide8
		mic3d_subdivide9 mic3d_subdivide10 mic3d_subdivide11 mic3d_mode2 mic3d_mode12 mic3d_mode20 mic3d_mode26
		mic3d_mode45 mic3d_mode_ortho12)
	get_target_property(_definitions ${_disc} COMPILE_DEFINITIONS)
	if(NOT _definitions)
		set(_definitions "")
	endif()
	set(_source main.c)
	if(_disc MATCHES "^mic3d_(insert|subdivide)")
		set(_source ${CMAKE_MATCH_1}.c)
	endif()
	saturn_add_disc(${_disc}_split
		SOURCES ${_source}
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(${_disc}_split PRIVATE ${_definitions} MIC3D_SPLIT=1)
endforeach()

# libmic3d on both SH-2 (#115, #14): dual.c draws dual.h's grids by the master alone and split, step by step, and
# leaves both ways' times and hashes in VDP2 VRAM and on the screen; dual.py checks them.
saturn_add_disc(mic3d_dual
	SOURCES dual.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D DUAL"
)

# The scenes of special faces (#884, #1014): cut by the near and guard planes, drawn as pieces, and
# unlit Gouraud faces turned, dual.h's DUAL_SCENE_*. dual.py checks them as mic3d_dual and prints how many.
foreach(_case IN ITEMS "mic3d_dual_cut 1" "mic3d_dual_pieces 2" "mic3d_dual_turned 3")
	separate_arguments(_case)
	list(GET _case 0 _name)
	list(GET _case 1 _scene)
	saturn_add_disc(${_name}
		SOURCES dual.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D DUAL"
	)
	target_compile_definitions(${_name} PRIVATE MIC3D_DUAL_SCENE=${_scene})
	# slave.h, libmic3d's internal header
	target_include_directories(${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
endforeach()

# The control of the split's coherence (#115): mic3d_dual with the job system's cpu_job.c (libjanus, #49) built into
# the program without the slave's purge of a job's argument block, which is libmic3d's job for the slave's half of
# a mesh: the slave reads the job its cache kept from the mesh before (the SH-2's cache has no snoop function,
# SH7604 hardware manual 8.5.2 and 8.5.3, p.227), so its two ways' lists must differ, on the console and on an
# emulator with the data cache (#116). The program's copy is linked in place of the library's. The copy is made
# from cpu_job.c at configure time, and a cpu_job.c without that line stops the configure: the control follows the
# real code, as tests/jobs' controls do.
set(_job_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus/scu/bus/cpu/cpu_job.c")
set(_job_purge "cpu_cache_area_purge(arg, arg_size);")
file(READ "${_job_source}" _job)
set(_job_source_text "${_job}")
string(FIND "${_job}" "${_job_purge}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_dual_stale: ${_job_source} has no '${_job_purge}' to leave out")
endif()
string(REPLACE "${_job_purge}" "/* mic3d_dual_stale: the job's purge left out (CMakeLists.txt) */" _job "${_job}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_job_source}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_stale.c" CONTENT "${_job}" @ONLY NEWLINE_STYLE UNIX)
# Since the faces split (#871) the slave works out part of each mesh's faces after its points, which takes its
# 4 KB cache from the job's lines (and purges it before the faces): with the job's purge left out the lists came
# out equal in 32 of 32 steps on the native, and so they did with the faces' purge left out too (main's libmic3d:
# 0 of 32). So the control also links a copy of libmic3d's render.c that never gives the slave faces, the points'
# split alone, where the job's purge is what keeps the slave's job fresh. The faces' purge has its own control,
# samples/demo3d's demo3d_lists_stale. No CMAKE_CONFIGURE_DEPENDS on render.c here: samples/demo3d names it, and
# ninja refuses two directories naming the same file ("multiple rules generate"); a build without the samples
# copies render.c again at its next configure.
set(_render_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/render.c")
set(_faces_min "#define SPLIT_FACES_MIN    2")
file(READ "${_render_source}" _render)
string(FIND "${_render}" "${_faces_min}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_dual_stale: ${_render_source} has no '${_faces_min}' to change")
endif()
string(REPLACE "${_faces_min}"
	"#define SPLIT_FACES_MIN    0xFFFFFFFFUL /* mic3d_dual_stale: no faces for the slave (CMakeLists.txt) */"
	_render "${_render}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/render_points_split.c" CONTENT "${_render}" @ONLY
	NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_dual_stale
	SOURCES dual.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_stale.c" "${CMAKE_CURRENT_BINARY_DIR}/render_points_split.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D DUAL"
)
target_compile_definitions(mic3d_dual_stale PRIVATE MIC3D_DUAL_STALE=1)
# render.c's own headers, libmic3d's internal ones
target_include_directories(mic3d_dual_stale PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")

# The split's hand-off timed (#328): mic3d_dual with the job system's counters on and its costs on page 1 (dual.c's
# MIC3D_DUAL_COSTS), which dual.py --costs reads. Its control, mic3d_dual_costs_pad, links a copy of cpu_job.c whose
# slave spins DUAL_PAD_TICKS after each job, from when the master waits for it (dual.c's dual_slave_pad): what the
# split master takes over mic3d_dual_costs must all be in the master's wait, and what the master does itself must not
# move (dual.py --pad). mic3d_dual_costs_points is the control of the other wait, the master's for the slave's points
# (#1003): it links a copy of libmic3d's slave.c that works its points out twice, so that wait grows by what the slave
# takes more, and again the master's own work must not move (dual.py --points).
saturn_add_disc(mic3d_dual_costs
	SOURCES dual.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D COSTS"
)
target_compile_definitions(mic3d_dual_costs PRIVATE MIC3D_DUAL_COSTS=1)
set(_job_run "\t\trun(arg);\n")
set(_job_extern "extern void __crash_slave_check(void);")
set(_job_idle_start "\t\tcpu_perf_start(&_costs[CPU_JOBS_COST_MASTER_WAIT]);\n\t}\n\tfor (;;) {\n")
set(_job_idle_stop "\t\tcpu_perf_stop(&_costs[CPU_JOBS_COST_MASTER_WAIT]);\n\t}\n\t// Checked again")
foreach(_needed IN ITEMS "${_job_run}" "${_job_extern}" "${_job_idle_start}" "${_job_idle_stop}")
	string(FIND "${_job_source_text}" "${_needed}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "mic3d_dual_costs_pad: ${_job_source} has no '${_needed}' to pad the slave's jobs at")
	endif()
endforeach()
string(REPLACE "${_job_run}" "${_job_run}\t\tdual_slave_pad();\n" _job_pad "${_job_source_text}")
string(REPLACE "${_job_extern}"
	"${_job_extern}\nextern void dual_slave_pad(void);\nextern void dual_master_waits(uint32_t waits);"
	_job_pad "${_job_pad}")
string(REPLACE "${_job_idle_start}" "\t\tdual_master_waits(1);\n${_job_idle_start}" _job_pad "${_job_pad}")
string(REPLACE "${_job_idle_stop}" "\t\tdual_master_waits(0);\n${_job_idle_stop}" _job_pad "${_job_pad}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_pad.c" CONTENT "${_job_pad}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_dual_costs_pad
	SOURCES dual.c "${CMAKE_CURRENT_BINARY_DIR}/cpu_job_pad.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D COSTS"
)
target_compile_definitions(mic3d_dual_costs_pad PRIVATE MIC3D_DUAL_COSTS=1 MIC3D_DUAL_COSTS_PAD=1)
# No CMAKE_CONFIGURE_DEPENDS on slave.c, as on render.c above: samples/demo3d names it.
set(_slave_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/slave.c")
set(_slave_points "\t__points_xform(job);\n")
file(READ "${_slave_source}" _slave)
string(FIND "${_slave}" "${_slave_points}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_dual_costs_points: ${_slave_source} has no '${_slave_points}' to do twice")
endif()
string(REPLACE "${_slave_points}" "${_slave_points}${_slave_points}" _slave "${_slave}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/slave_points_twice.c" CONTENT "${_slave}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_dual_costs_points
	SOURCES dual.c "${CMAKE_CURRENT_BINARY_DIR}/slave_points_twice.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D COSTS"
)
target_compile_definitions(mic3d_dual_costs_points PRIVATE MIC3D_DUAL_COSTS=1 MIC3D_DUAL_COSTS_POINTS=1)
target_include_directories(mic3d_dual_costs_points PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
# libmic3d's faces lit flat and depth cued (#574): face_shade.c draws face_shade.h's faces, and face_shade.py checks
# each one's CMDCOLR, CMDPMOD and CMDGRDA against mic3d.h's arithmetic. Its two controls link the program with a copy
# of libmic3d's shade.c with one line changed, in place of the library's: mic3d_face_shade_unturned lights each face
# by its normal as the mesh has it, not turned into the world (the light matrix, not the world light matrix), and
# mic3d_face_shade_unclamped gives a face its level not kept in the tables; for #580's rules,
# mic3d_face_shade_unsided gives one light's level as if every face were seen from its front, and
# mic3d_face_shade_unkept keeps the shift's level below twice the tables. All four must fail face_shade.py, which runs
# them with --control. The copies are made at configure time, and a shade.c without the line stops the configure:
# the controls follow the real code, as mic3d_dual_stale does.
saturn_add_disc(mic3d_face_shade
	SOURCES face_shade.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D SHADE"
)
set(_shade_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
set(_shade_source "${_shade_dir}/shade.c")
file(READ "${_shade_source}" _shade)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_shade_source}")
foreach(_control IN ITEMS unturned unclamped unsided unkept)
	if(_control STREQUAL "unturned")
		set(_line "__light_channels(light_matrix,")
		set(_wrong "__light_channels(__state.light->light_matrix, /* ${_control}: CMakeLists.txt */")
	elseif(_control STREQUAL "unsided")
		set(_line "light_level_one(fix16_vec3_dot(row, normal), back_seen)")
		set(_wrong "light_level_one(fix16_vec3_dot(row, normal), false /* ${_control}: CMakeLists.txt */)")
	elseif(_control STREQUAL "unkept")
		set(_line "render->depth_cue_range_log2, render->depth_cue_levels_log2, render->depth_cue_slot);")
		set(_wrong "render->depth_cue_range_log2 + 1, render->depth_cue_levels_log2 + 1, render->depth_cue_slot); /* ${_control}: CMakeLists.txt */")
	else()
		set(_line "const int32_t kept = clamp(level, 0, (int32_t)render->depth_cue_count - 1);")
		set(_wrong "const int32_t kept = level; /* ${_control}: CMakeLists.txt */")
	endif()
	string(FIND "${_shade}" "${_line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "mic3d_face_shade_${_control}: ${_shade_source} has no '${_line}' to change")
	endif()
	string(REPLACE "${_line}" "${_wrong}" _copy "${_shade}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shade_${_control}.c" CONTENT "${_copy}" @ONLY
		NEWLINE_STYLE UNIX)
	saturn_add_disc(mic3d_face_shade_${_control}
		SOURCES face_shade.c "${CMAKE_CURRENT_BINARY_DIR}/shade_${_control}.c"
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D SHADE"
	)
	# shade.c's own headers, libmic3d's internal ones
	target_include_directories(mic3d_face_shade_${_control} PRIVATE "${_shade_dir}")
endforeach()

# libmic3d's depth cue from a table of colours (#1141): cue_colors.c draws cue_colors.h's scene on one CPU, split and by
# render_meshes_xform, and cue_colors.py checks each face's words and that the three lists are the same. Its control
# links the program with a copy of libmic3d's shade.c that gives every face the first row, and must fail. The split one is
# not named <disc>_split: split.py compares the whole of VDP1 VRAM of every pair named so, and each of these leaves its
# own ticks there.
set(_ways "" _two_cpus _batch)
set(_way 0)
foreach(_name IN LISTS _ways)
	saturn_add_disc(mic3d_cue_colors${_name}
		SOURCES cue_colors.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D FOG"
	)
	target_compile_definitions(mic3d_cue_colors${_name} PRIVATE CUE_WAY=${_way})
	math(EXPR _way "${_way} + 1")
endforeach()
# With a texture's pieces set, split: the faces' loop apart for the table (render.c's _faces_cue_mixed).
saturn_add_disc(mic3d_cue_colors_pieces
	SOURCES cue_colors.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D FOG"
)
target_compile_definitions(mic3d_cue_colors_pieces PRIVATE CUE_WAY=1 CUE_PIECES=1)
# What a face costs with each (cue_colors.py --costs): the same program against a libmic3d without the table is built
# with CUE_COSTS_NO_COLORS.
saturn_add_disc(mic3d_cue_costs
	SOURCES cue_costs.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D COSTS"
)
set(_line "(row * faces->cue_levels)")
string(FIND "${_shade}" "${_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_cue_colors_control: ${_shade_source} has no '${_line}' to change")
endif()
string(REPLACE "${_line}" "(0 * row) /* mic3d_cue_colors_control: CMakeLists.txt */" _copy "${_shade}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shade_cue_colors.c" CONTENT "${_copy}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_cue_colors_control
	SOURCES cue_colors.c "${CMAKE_CURRENT_BINARY_DIR}/shade_cue_colors.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D FOG"
)
target_include_directories(mic3d_cue_colors_control PRIVATE "${_shade_dir}")

# The faces libmic3d's Gouraud depth cue leaves alone (#1237): cue_modes.c draws cue_modes.h's scene with the cue and
# without it, and cue_modes.py compares the two lists command by command. The control links the program with a copy of
# libmic3d's render.c whose cue takes every face, and must fail. A disc with the cue and its _off are one program but
# for CUE_ON.
# With pieces set the batch draws mesh by mesh: its discs have none.
foreach(_disc IN ITEMS
	"mic3d_cue_modes CUE_WAY=0 CUE_ON=1"
	"mic3d_cue_modes_off CUE_WAY=0 CUE_ON=0"
	"mic3d_cue_modes_two_cpus CUE_WAY=1 CUE_ON=1"
	"mic3d_cue_modes_batch CUE_WAY=2 CUE_ON=1 CUE_NO_PIECES=1"
	"mic3d_cue_modes_batch_off CUE_WAY=2 CUE_ON=0 CUE_NO_PIECES=1"
	"mic3d_cue_modes_flat CUE_WAY=1 CUE_ON=1 CUE_FLAT=1"
	"mic3d_cue_modes_flat_off CUE_WAY=1 CUE_ON=0 CUE_FLAT=1")
	string(REPLACE " " ";" _disc "${_disc}")
	list(POP_FRONT _disc _name)
	saturn_add_disc(${_name}
		SOURCES cue_modes.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D CUE"
	)
	target_compile_definitions(${_name} PRIVATE ${_disc})
endforeach()
set(_line "_face_cue_takes(uint32_t draw_mode, uint32_t color, bool textured)\n{\n")
set(_render_modes_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/render.c")
file(READ "${_render_modes_source}" _render_modes)
string(FIND "${_render_modes}" "${_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_cue_modes_control: ${_render_modes_source} has no _face_cue_takes to change")
endif()
string(REPLACE "${_line}" "${_line}    return true; /* mic3d_cue_modes_control: CMakeLists.txt */\n" _copy
	"${_render_modes}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/render_cue_modes.c" CONTENT "${_copy}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_cue_modes_control
	SOURCES cue_modes.c "${CMAKE_CURRENT_BINARY_DIR}/render_cue_modes.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D CUE"
)
target_include_directories(mic3d_cue_modes_control PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")

# libmic3d's cull of a whole mesh (#870): cull.c draws cull.h's steps with the cull and without it, and the command
# lists must be the same; cull.py checks them. One disc for each display mode of MIC3D_CULL_MODE (cull.h's CULL_MODE_*:
# 352x224, double-density interlace, 640 dots), whose dots change the sides' planes. The controls must fail cull.py:
# mic3d_cull_control's spheres are too small, and mic3d_cull_unstretched has a copy of libmic3d's cull.c that takes no
# matrix to stretch a mesh.
foreach(_disc IN ITEMS mic3d_cull mic3d_cull_interlace mic3d_cull_hires mic3d_cull_control)
	saturn_add_disc(${_disc}
		SOURCES cull.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D CULL"
	)
endforeach()
target_compile_definitions(mic3d_cull_interlace PRIVATE MIC3D_CULL_MODE=1)
target_compile_definitions(mic3d_cull_hires PRIVATE MIC3D_CULL_MODE=2)
target_compile_definitions(mic3d_cull_control PRIVATE MIC3D_CULL_CONTROL=1)

set(_cull_source "${_shade_dir}/cull.c")
file(READ "${_cull_source}" _cull)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cull_source}")
set(_line "if (square <= (CULL_ONE + CULL_STRETCH_SLACK)) {")
string(FIND "${_cull}" "${_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_cull_unstretched: ${_cull_source} has no '${_line}' to change")
endif()
string(REPLACE "${_line}" "if (square >= 0) { /* mic3d_cull_unstretched: CMakeLists.txt */" _copy "${_cull}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cull_unstretched.c" CONTENT "${_copy}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_cull_unstretched
	SOURCES cull.c "${CMAKE_CURRENT_BINARY_DIR}/cull_unstretched.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D CULL"
)
target_compile_definitions(mic3d_cull_unstretched PRIVATE MIC3D_CULL_UNSTRETCHED=1)
target_include_directories(mic3d_cull_unstretched PRIVATE "${_shade_dir}")

# libmic3d's levels of detail (#705): level.c takes level.h's model away from the camera and back, and level.py checks
# the level each distance takes against the projection, and its list. mic3d_level_hires does it at 640 dots, where the
# model is twice as many dots across. The control picks with no margin.
foreach(_disc IN ITEMS mic3d_level mic3d_level_hires mic3d_level_control)
	saturn_add_disc(${_disc}
		SOURCES level.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D LEVEL"
	)
endforeach()
target_compile_definitions(mic3d_level_hires PRIVATE MIC3D_LEVEL_HIRES=1)
target_compile_definitions(mic3d_level_control PRIVATE MIC3D_LEVEL_CONTROL=1)

# libmic3d's texture sets (#700): textures.c draws a wall of pictures larger than VDP1 VRAM, and textures.py checks that
# each one drawn had its own dots there, what each frame loaded, and that two runs are the same. The control keeps no
# picture of the last list. ../texture_set checks the set's choices on the PC. The order control (#1264) links a copy
# of texture_set.c that takes a load in the DMA queue as there at once, and its sweep must draw other dots.
foreach(_disc IN ITEMS mic3d_textures mic3d_textures_control)
	saturn_add_disc(${_disc}
		SOURCES textures.c
		LIBRARIES mic3d layer2d
		IP_TITLE "SATURN-FULLSET MIC3D TEXTURES"
	)
endforeach()
target_compile_definitions(mic3d_textures_control PRIVATE MIC3D_TEXTURES_CONTROL=1)

set(_set_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/texture_set.c")
set(_set_ticket "held->user = __texture_set_queue_ticket(mark);")
file(READ "${_set_source}" _set)
string(FIND "${_set}" "${_set_ticket}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_textures_order_control: ${_set_source} has no '${_set_ticket}' to change")
endif()
string(REPLACE "${_set_ticket}"
	"held->user = 0; (void)mark; /* mic3d_textures_order_control: the old order (CMakeLists.txt) */"
	_set "${_set}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/texture_set_old_order.c" CONTENT "${_set}" @ONLY
	NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_textures_order_control
	SOURCES textures.c "${CMAKE_CURRENT_BINARY_DIR}/texture_set_old_order.c"
	LIBRARIES mic3d layer2d
	IP_TITLE "SATURN-FULLSET MIC3D TEXTURES"
)
target_include_directories(mic3d_textures_order_control PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")

# libmic3d's occluders and portals (#702): hide.c draws hide.h's steps with their tests and without them, and hide.py
# checks that the two pictures, read from the VDP1's frame buffer, are the same dot for dot. The control gives libmic3d
# occluders larger than they are drawn, and portals smaller than what is compared.
foreach(_disc IN ITEMS mic3d_hide mic3d_hide_control)
	saturn_add_disc(${_disc}
		SOURCES hide.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D HIDE"
	)
endforeach()
target_compile_definitions(mic3d_hide_control PRIVATE MIC3D_HIDE_CONTROL=1)

# What a portal does with the faces that cross its sides (#1016): portal.c draws portal.h's wall whole, clipped by the
# VDP1 and cut, and portal.py prints what each costs and checks the pictures.
saturn_add_disc(mic3d_portal
	SOURCES portal.c
	LIBRARIES mic3d meter
	IP_TITLE "SATURN-FULLSET MIC3D PORTAL"
)

# A run of the program's commands at one depth (#1145): runs.c's cases, runs.h's RUNS_CASE_, the second the control,
# whose picture runs.py must find different.
foreach(_case RANGE 3)
	saturn_add_disc(mic3d_runs${_case}
		SOURCES runs.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D RUNS"
	)
	target_compile_definitions(mic3d_runs${_case} PRIVATE MIC3D_RUNS_CASE=${_case})
endforeach()

# satasset's 3D textures in 16 and 256 colours (#704): texture_colors.c draws texture_colors.obj (texture_colors.py --make
# writes it, its MTL and its picture) converted in RGB, in 16 colours, in 256 and mixed, beside each other, and
# texture_colors.py checks the command list, the characters and that the four look the same. The control doesn't give the
# faces' lookup tables and colour banks their places, and must fail.
foreach(_disc IN ITEMS mic3d_texture_colors mic3d_texture_colors_control)
	saturn_add_disc(${_disc}
		SOURCES texture_colors.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D COLORS"
	)
	saturn_add_asset(${_disc} texture_colors.obj FORMAT mesh NAME texture_rgb)
	saturn_add_asset(${_disc} texture_colors.obj FORMAT mesh COLORS 16 NAME texture_lookup)
	saturn_add_asset(${_disc} texture_colors.obj FORMAT mesh COLORS 256 NAME texture_bank)
	saturn_add_asset(${_disc} texture_colors.obj FORMAT mesh COLORS 16 COLORS_MATERIAL window 256 NAME texture_mixed)
endforeach()
target_compile_definitions(mic3d_texture_colors_control PRIVATE MIC3D_TEXTURE_COLORS_CONTROL=1)

# satasset's --optimize (#699): optimize.c draws optimize_quads.obj, a command a face, over the same model's triangles in
# optimize_triangles.gltf (optimize.py --make writes both), paired and merged, in four poses, and optimize.py checks that
# the second takes fewer commands and draws the same picture. The control leaves out one of its faces, and must fail.
foreach(_disc IN ITEMS mic3d_optimize mic3d_optimize_control)
	saturn_add_disc(${_disc}
		SOURCES optimize.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D OPTIMIZE"
	)
	saturn_add_asset(${_disc} optimize_quads.obj FORMAT mesh OPTIMIZE none)
	saturn_add_asset(${_disc} optimize_triangles.gltf FORMAT mesh)
endforeach()
target_compile_definitions(mic3d_optimize_control PRIVATE MIC3D_OPTIMIZE_CONTROL=1)

# A model animated by its points (#1047): frames.c draws each frame of the walker sample's model, from its eight COLLADA
# files as one model in 16 bits a number and in 8, and from each file as a still model of its own, and compares the
# command lists. The control compares each frame with the next one's still model, and must fail.
set(_walk "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/walker")
set(_walk_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _walk_frames "${_walk}/walk_${_frame}.dae")
endforeach()
foreach(_disc IN ITEMS mic3d_frames mic3d_frames_control)
	saturn_add_disc(${_disc}
		SOURCES frames.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D FRAMES"
	)
	saturn_add_asset(${_disc} "${_walk}/walk_0.dae" FORMAT mesh FRAMES ${_walk_frames} NAME walk)
	saturn_add_asset(${_disc} "${_walk}/walk_0.dae" FORMAT mesh FRAMES ${_walk_frames} FRAME_BITS 8 NAME walk_bytes)
	foreach(_frame RANGE 0 7)
		saturn_add_asset(${_disc} "${_walk}/walk_${_frame}.dae" FORMAT mesh NAME still_${_frame})
	endforeach()
endforeach()
target_compile_definitions(mic3d_frames_control PRIVATE MIC3D_FRAMES_CONTROL=1)

# A model that carries its light (#957): baked.c draws one room twice, baked_vertex.gltf with its light in COLOR_0, which
# baked.py --make worked out, and baked_lamps.obj with satasset's from baked_lamps.txt's lamps, and baked.py checks each
# face's Gouraud table against the lamps. The control changes the tables' colours, and must fail.
foreach(_disc IN ITEMS mic3d_baked mic3d_baked_control)
	saturn_add_disc(${_disc}
		SOURCES baked.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D BAKED"
	)
	saturn_add_asset(${_disc} baked_vertex.gltf FORMAT mesh)
	saturn_add_asset(${_disc} baked_lamps.obj FORMAT mesh LAMPS baked_lamps.txt)
endforeach()
target_compile_definitions(mic3d_baked_control PRIVATE MIC3D_BAKED_CONTROL=1)

# The baked lamps that change (#1010): lamps.c draws lamps_room.obj, lit by lamps_room.txt's lamps (lamps.py --make writes
# both), as it was baked and beside it with one lamp switched off and another turned down by lamp_group_set. The control
# switches the lamp by the other group's tables, and must fail.
foreach(_disc IN ITEMS mic3d_lamps mic3d_lamps_control)
	saturn_add_disc(${_disc}
		SOURCES lamps.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D LAMPS"
	)
	saturn_add_asset(${_disc} lamps_room.obj FORMAT mesh COLORS 16 LAMPS lamps_room.txt)
endforeach()
target_compile_definitions(mic3d_lamps_control PRIVATE MIC3D_LAMPS_CONTROL=1)

# The levels of detail satasset makes (#1015): reduce.c draws reduce_cask.obj (reduce.py --make writes it, its lamps and its
# pictures) at the sizes where each level takes its place, whole above and by its level below, and reduce.py checks that
# the two show the same within reduce.h's REDUCE_ERROR dots. The control draws the last level at every size, and must fail.
foreach(_disc IN ITEMS mic3d_reduce mic3d_reduce_control)
	saturn_add_disc(${_disc}
		SOURCES reduce.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D REDUCE"
	)
	saturn_add_asset(${_disc} reduce_cask.obj FORMAT mesh LAMPS reduce_cask.txt LEVEL_FACES 100 66 28 LEVEL_ERROR 2)
endforeach()
target_compile_definitions(mic3d_reduce_control PRIVATE MIC3D_REDUCE_CONTROL=1)

# And a count the model can't get to, which no build asks for but reduce.py --build: it must fail, saying the fewest.
saturn_asset_file(_unreached reduce_cask.obj NAME REDUCE.MSH FORMAT mesh LEVEL_FACES 100 1 SYMBOL reduce_unreached)
add_custom_target(mic3d_reduce_unreached DEPENDS "${_unreached}")

# The point lights (#958): point.c lights lamps.py's room, baked, of 16 colours and with lamps that change, and a ball with a
# normal a point (point.py --make writes it), and point.py works out every table again in floating point. The control's
# light is off its place, and must fail. The refused ones ask for a light on a face of 256 colours, with
# RENDER_FLAGS_LIGHTING on and with the depth cue on, and must stop on the assert.
foreach(_disc IN ITEMS mic3d_point mic3d_point_control mic3d_point_refused_palette mic3d_point_refused_lighting mic3d_point_refused_cue)
	saturn_add_disc(${_disc}
		SOURCES point.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D POINT"
	)
	saturn_add_asset(${_disc} lamps_room.obj FORMAT mesh COLORS 16 LAMPS lamps_room.txt)
	saturn_add_asset(${_disc} point_ball.obj FORMAT mesh)
endforeach()
target_compile_definitions(mic3d_point_control PRIVATE MIC3D_POINT_CONTROL=1)
target_compile_definitions(mic3d_point_refused_palette PRIVATE MIC3D_POINT_REFUSED=1)
target_compile_definitions(mic3d_point_refused_lighting PRIVATE MIC3D_POINT_REFUSED=2)
target_compile_definitions(mic3d_point_refused_cue PRIVATE MIC3D_POINT_REFUSED=3)

# The pieces libmic3d picks (#959): room.c goes down room.h's corridor three times, whole, in the program's pieces and in
# libmic3d's, and room.py prints what each costs.
saturn_add_disc(mic3d_room
	SOURCES room.c
	LIBRARIES mic3d layer2d meter
	IP_TITLE "SATURN-FULLSET MIC3D ROOM"
)

# A model drawn from the lists of the side it is seen from (#1048): fixed.c asks where the camera may be for the walker's, and
# fixed.py works the answers out again. The refused one draws from out of the range, and must stop on the assert.
set(_walker "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/walker")
set(_walk_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _walk_frames "${_walker}/walk_${_frame}.dae")
endforeach()
foreach(_disc IN ITEMS mic3d_fixed mic3d_fixed_refused)
	saturn_add_disc(${_disc}
		SOURCES fixed.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D FIXED"
	)
	saturn_add_asset(${_disc} "${_walker}/walk_0.dae" FORMAT mesh FRAMES ${_walk_frames} FRAME_NORMALS none NAME walk
		VIEW "${_walker}/walk.view" FIXED)
endforeach()
target_compile_definitions(mic3d_fixed_refused PRIVATE MIC3D_FIXED_REFUSED=1)

# Animated models and fixed lists in a list (#1156): instances.c draws the walker's frames, one of them from its list, and a
# still model from its own, among plain ones, by the four calls and by render_meshes_post and render_meshes_xform, with one
# CPU and with two, and compares. The control's lists hold the next frame, and the refused one posts a fixed model the camera
# is out of the range of.
foreach(_disc IN ITEMS mic3d_instances mic3d_instances_control mic3d_instances_refused)
	saturn_add_disc(${_disc}
		SOURCES instances.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D INSTANCES"
	)
	saturn_add_asset(${_disc} "${_walker}/walk_0.dae" FORMAT mesh FRAMES ${_walk_frames} NAME walk
		VIEW "${_walker}/walk.view" FIXED)
	saturn_add_asset(${_disc} "${_walker}/walk_0.dae" FORMAT mesh NAME still VIEW "${_walker}/walk.view" FIXED)
endforeach()
target_compile_definitions(mic3d_instances_control PRIVATE MIC3D_INSTANCES_CONTROL=1)
target_compile_definitions(mic3d_instances_refused PRIVATE MIC3D_INSTANCES_REFUSED=1)
