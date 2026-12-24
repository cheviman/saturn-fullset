# Name:         CMakeLists.txt
# Description:  The 3D tech demo (#666): main.c draws make_models.py's models, converted by satasset's mesh format,
#               with libmic3d, lit flat and depth-cued, on both SH-2s. It builds in the SDK's tree (sdk/CMakeLists.txt)
#               and on its own against an installed Janus, as a project janus new makes: copy this folder, give it a
#               CMakeUserPresets.json naming the Janus (the template's), and cmake --preset saturn. check/ is its
#               janus check: the frame in the hold under the title (README.md). In the SDK's tree it also builds the
#               checks of #871 (demo3d.py): the command lists' discs, split, alone and their control, and the A/B's
#               placement discs.
# Version:      0.2.3
# Created:      17-12-2026
# Modified:     24-12-2026 (0.2.3: the discs of the purge's A/B, #882);
#               18-12-2026 (0.2.2: the obelisks and rings converted with DEMO_STANDING_SORT, #894);
#               17-12-2026 (0.2.0: the lists' discs and the placement discs, #871; 0.2.1: the cache's control)
# Author:       Sebastian Toyos

# On its own, the project and the installed Janus; in the SDK's tree, sdk/CMakeLists.txt has done both.
if(NOT COMMAND saturn_add_disc)
	cmake_minimum_required(VERSION 3.21)
	project(demo3d LANGUAGES C CXX ASM)
	find_package(Janus 0.1 REQUIRED)
endif()

saturn_add_disc(demo3d
	SOURCES main.c
	LIBRARIES mic3d meter
	IP_TITLE "JANUS 3D TECH DEMO"
)

# make_models.py writes these; satasset gives each its const mesh_t, named as the file.
set(_models obelisk pyramid ring crystal)
foreach(_x 0 1 2 3)
	foreach(_z 0 1 2 3)
		list(APPEND _models ground${_x}${_z})
	endforeach()
endforeach()

# How the obelisks' and the rings' faces are sorted (mic3d/types.h's sort_type_t, satasset's SORT): by their nearest
# corner. libmic3d draws a frame's faces far to near by one depth each, and satasset gives every face its centre's
# unless told otherwise (the mean of corners A and C). An obelisk's side, 220 units high, and the flat valley's face in
# front of its foot, 100 wide, then cross in depth, and frame to frame either can come first: the ground covered the
# foot in one frame and not the next (#893; the console's T-889 and J-889 runs, the obelisk on the right). A ring's
# lowest segment, 11 units over the valley (demo3d.h's DEMO_RING_HEIGHT), swapped with the valley face under it the
# same way. By its nearest corner a standing face sorts in front of the ground it stands on, the whole foot shown. The
# pyramids and the crystals keep the centre: the pyramids stand on the hills, which must still cover what is behind
# them, and the crystals float over them. The ground keeps it too: by its farthest corner a hill's big face went
# behind a far ring and the ring showed through it (#893's measurements, README.md).
set(DEMO_STANDING_SORT SORT_TYPE_MIN)
set(_standing obelisk ring)

# The cull's control (demo3d.py --cull): the same demo with its clock counted in frames drawn, not in fields, so a frame
# count is the same picture whatever the frame rate, with the cull and without it.
set(_discs demo3d)
foreach(_case IN ITEMS "demo3d_frames 0" "demo3d_frames_nocull 1")
	separate_arguments(_case)
	list(GET _case 0 _name)
	list(GET _case 1 _nocull)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES mic3d meter
		IP_TITLE "JANUS 3D TECH DEMO"
	)
	# 4 fields a frame: the native's rate before the cull (README.md).
	target_compile_definitions(${_name} PRIVATE DEMO_CLOCK_FRAMES=4)
	if(_nocull)
		target_compile_definitions(${_name} PRIVATE DEMO_NO_CULL)
	endif()
	list(APPEND _discs ${_name})
endforeach()

# The checks of #871, in the SDK's tree only: they read libmic3d's source, which an installed Janus doesn't have.
set(_mic3d_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
if(EXISTS "${_mic3d_dir}/render.c")
	# The command lists' check (demo3d.py --lists): the demo with its clock in frames drawn, each frame's command
	# list hashed (main.c's DEMO_LIST_HASHES), split and on the master alone; both must give the same lists. Its
	# control links a copy of libmic3d's render.c whose join takes the slave's faces last to first, in place of the
	# library's: its lists must differ. The copy is made at configure time, and a render.c without the line stops
	# the configure, so the control follows the real code (tests/mic3d's controls do the same).
	set(_render_source "${_mic3d_dir}/render.c")
	file(READ "${_render_source}" _render)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_render_source}")
	set(_join_line "const split_face_t * const record = &records[r];")
	string(FIND "${_render}" "${_join_line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "demo3d_lists_control: ${_render_source} has no '${_join_line}' to change")
	endif()
	string(REPLACE "${_join_line}"
		"const split_face_t * const record = &records[count - 1 - r]; /* demo3d_lists_control: CMakeLists.txt */"
		_render "${_render}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/render_join_reversed.c" CONTENT "${_render}" @ONLY
		NEWLINE_STYLE UNIX)
	# The cache's control, demo3d_lists_stale: a copy of slave.c without the slave's purge before its faces, so
	# the slave reads what its cache holds of the master's points and state from an earlier mesh (the SH-2's
	# cache has no snoop, SH7604 hardware manual 8.5.2 and 8.5.3, p.227, and the native keeps it as the console
	# does, #116): its lists must differ.
	set(_slave_source "${_mic3d_dir}/slave.c")
	file(READ "${_slave_source}" _slave)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_slave_source}")
	set(_purge_line "cpu_cache_purge();\n\n\t\t*THROUGH(&_faces_count)")
	string(FIND "${_slave}" "${_purge_line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "demo3d_lists_stale: ${_slave_source} has no slave purge before its faces to leave out")
	endif()
	string(REPLACE "${_purge_line}"
		"/* demo3d_lists_stale: the purge left out (CMakeLists.txt) */\n\n\t\t*THROUGH(&_faces_count)"
		_slave "${_slave}")
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/slave_stale.c" CONTENT "${_slave}" @ONLY
		NEWLINE_STYLE UNIX)
	# The purge's A/B (#882), demo3d_lists_area and demo3d_area: a copy of slave.c that purges, by area, what this
	# demo's faces read in place of the whole cache, so the slave keeps its code's lines. The mesh's own arrays are in
	# it, as the whole purge has them, since a program may write its mesh between frames; a textured or subdivided
	# mesh would add its tables. The lists must be the master's.
	file(READ "${_slave_source}" _slave)
	string(REPLACE "${_purge_line}" [=[
/* demo3d_lists_area: area purges in place of the whole one (CMakeLists.txt) */
		const faces_t * const read = &mesh_job->faces;
		const uint32_t from = mesh_job->faces_first;
		const uint32_t faces_count = mesh_job->faces_count;
		const light_t * const light = __state.light;

		cpu_cache_area_purge(__state.render, sizeof(render_t));
		cpu_cache_area_purge(__state.light, sizeof(light_t));
		cpu_cache_area_purge(light->world_light_matrix, sizeof(fix16_mat33_t));
		cpu_cache_area_purge(light->color_matrix, sizeof(fix16_mat33_t));
		// The master's points: the slave's own are in its cache as it wrote them
		cpu_cache_area_purge((void *)read->screen_points, job->first * sizeof(screen_point_t));
		cpu_cache_area_purge((void *)read->depth_values, job->first * sizeof(depth_value_t));
		if (job->lit) {
			cpu_cache_area_purge((void *)read->colors, job->first * sizeof(rgb1555_t));
		}
		cpu_cache_area_purge((void *)&read->polygons[from], faces_count * sizeof(polygon_t));
		cpu_cache_area_purge((void *)&read->attributes[from], faces_count * sizeof(attribute_t));
		if ((read->modes & FACES_FLAT) != 0) {
			cpu_cache_area_purge((void *)&__state.render->mesh->polygon_normals[from],
			    faces_count * sizeof(fix16_vec3_t));
		}

		*THROUGH(&_faces_count)]=] _slave "${_slave}")
	string(PREPEND _slave "#include \"light.h\"\n#include \"render.h\"\n#include \"state.h\"\n")
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/slave_area.c" CONTENT "${_slave}" @ONLY
		NEWLINE_STYLE UNIX)
	# For the console: the demo itself with it, whose LOOP row is read against demo3d's.
	saturn_add_disc(demo3d_area
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/slave_area.c"
		LIBRARIES mic3d meter
		IP_TITLE "JANUS 3D TECH DEMO AREA"
	)
	target_include_directories(demo3d_area PRIVATE "${_mic3d_dir}")
	list(APPEND _discs demo3d_area)
	foreach(_case IN ITEMS "demo3d_lists 0 0" "demo3d_lists_master 1 0" "demo3d_lists_control 0 1"
		"demo3d_lists_stale 0 2" "demo3d_lists_area 0 3")
		separate_arguments(_case)
		list(GET _case 0 _name)
		list(GET _case 1 _master)
		list(GET _case 2 _control)
		set(_sources main.c)
		if(_control EQUAL 1)
			list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/render_join_reversed.c")
		elseif(_control EQUAL 2)
			list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/slave_stale.c")
		elseif(_control EQUAL 3)
			list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/slave_area.c")
		endif()
		saturn_add_disc(${_name}
			SOURCES ${_sources}
			LIBRARIES mic3d meter
			IP_TITLE "JANUS 3D TECH DEMO"
		)
		target_compile_definitions(${_name} PRIVATE DEMO_CLOCK_FRAMES=4 DEMO_LIST_HASHES)
		if(_master)
			target_compile_definitions(${_name} PRIVATE DEMO_START_MASTER)
		endif()
		if(_control)
			# render.c's and slave.c's own headers, libmic3d's internal ones
			target_include_directories(${_name} PRIVATE "${_mic3d_dir}")
		endif()
		list(APPEND _discs ${_name})
	endforeach()

	# The A/B's placement (demo3d.py --ab): the demo with DEMO_TEXT_PAD instructions that never run before the code
	# linked after main.c's, so each disc puts libmic3d's code at another place in the SH-2's cache. Each is one rep
	# of the A/B, both ways on the same disc; the native moves with code placement by about 3 % (#666's notes).
	foreach(_pad IN ITEMS 1 2 3 4 5)
		math(EXPR _instructions "${_pad} * 104")
		saturn_add_disc(demo3d_pad${_pad}
			SOURCES main.c
			LIBRARIES mic3d meter
			IP_TITLE "JANUS 3D TECH DEMO"
		)
		target_compile_definitions(demo3d_pad${_pad} PRIVATE DEMO_TEXT_PAD=${_instructions})
		list(APPEND _discs demo3d_pad${_pad})
	endforeach()
endif()

foreach(_disc IN LISTS _discs)
	foreach(_model IN LISTS _models)
		set(_sort "")
		if(_model IN_LIST _standing)
			set(_sort SORT ${DEMO_STANDING_SORT})
		endif()
		saturn_add_asset(${_disc} models/${_model}.obj FORMAT mesh ${_sort})
	endforeach()
endforeach()
