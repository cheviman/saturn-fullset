# Name:         CMakeLists.txt
# Description:  The 3D tech demo (#666): main.c draws make_models.py's models, converted by satasset's mesh format,
#               with libmic3d, lit flat and depth-cued, on both SH-2s. It builds in the SDK's tree (sdk/CMakeLists.txt)
#               and on its own against an installed Janus, as a project janus new makes: copy this folder, give it a
#               CMakeUserPresets.json naming the Janus (the template's), and cmake --preset saturn. check/ is its
#               janus check: the frame in the hold under the title (README.md).
# Version:      0.1.0
# Created:      17-12-2026
# Modified:     17-12-2026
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

foreach(_disc IN LISTS _discs)
	foreach(_model IN LISTS _models)
		saturn_add_asset(${_disc} models/${_model}.obj FORMAT mesh)
	endforeach()
endforeach()
