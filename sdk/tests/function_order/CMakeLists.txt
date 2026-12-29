# Name:         CMakeLists.txt
# Description:  function_order_check.py's project (#703): the 3D tech demo (samples/demo3d) drawn a fixed number of
#               pictures, with its hashes of the command lists, on both SH-2s: as a program, and with all of it, libmic3d
#               too, in an overlay. Each disc takes the orders the script makes.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as tests/overlay is: in the repository's tree, SATURN_SDK is its sdk/ folder; on an installed
# Janus, find_package takes it.
cmake_minimum_required(VERSION 3.21)
project(function_order LANGUAGES C CXX ASM)

if(SATURN_SDK)
	add_subdirectory("${SATURN_SDK}" sdk)
else()
	find_package(Janus 0.1 REQUIRED)
endif()

set(ORDER_SAMPLE "" CACHE FILEPATH "the sample disc's order (satsym order)")
set(ORDER_PROGRAM "" CACHE FILEPATH "the overlay disc's program order")
set(ORDER_OVERLAY "" CACHE FILEPATH "the overlay disc's overlay order")

set(_demo3d "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/demo3d")
# The same pictures in every build: DEMO_CLOCK_FRAMES fields of the camera's clock a picture, whatever their speed, and
# each picture's command list hashed into the record (demo3d.h).
set(_definitions DEMO_CLOCK_FRAMES=4 DEMO_LIST_HASHES)

set(_sample_order "")
if(ORDER_SAMPLE)
	set(_sample_order FUNCTION_ORDER "${ORDER_SAMPLE}")
endif()
saturn_add_disc(function_order_sample
	SOURCES "${_demo3d}/main.c"
	LIBRARIES mic3d meter
	IP_TITLE "SATURN-FULLSET FUNCTION ORDER"
	${_sample_order}
)
target_compile_definitions(function_order_sample PRIVATE ${_definitions})

# The overlay disc: main.c, its main and user_init renamed, and libmic3d in the overlay; libmeter, whose state is cache-through, and
# libjanus resident.
set(_overlay_order "")
if(ORDER_OVERLAY)
	set(_overlay_order FUNCTION_ORDER "${ORDER_OVERLAY}")
endif()
saturn_add_overlay(function_order_overlay DRAW
	SOURCES "${_demo3d}/main.c"
	LIBRARIES mic3d
	${_overlay_order})
set(_program_order "")
if(ORDER_PROGRAM)
	set(_program_order FUNCTION_ORDER "${ORDER_PROGRAM}")
endif()
saturn_add_disc(function_order_overlay
	SOURCES main.c
	OVERLAY_REGION HIGH 0x40000
	LIBRARIES meter
	IP_TITLE "SATURN-FULLSET FUNCTION ORDER OVL"
	${_program_order}
)
target_compile_definitions(function_order_overlay_overlay_DRAW PRIVATE ${_definitions} main=demo3d_run
	user_init=demo3d_setup)

# make_models.py's models, as samples/demo3d's own CMakeLists gives them to its discs (DEMO_STANDING_SORT there).
set(_models obelisk pyramid ring crystal)
foreach(_x 0 1 2 3)
	foreach(_z 0 1 2 3)
		list(APPEND _models ground${_x}${_z})
	endforeach()
endforeach()
foreach(_disc IN ITEMS function_order_sample function_order_overlay)
	foreach(_model IN LISTS _models)
		set(_sort "")
		if(_model MATCHES "^(obelisk|ring)$")
			set(_sort SORT SORT_TYPE_MIN)
		endif()
		saturn_add_asset(${_disc} "${_demo3d}/models/${_model}.obj" FORMAT mesh ${_sort})
	endforeach()
endforeach()

# The overlay's sources include the models' headers, which the program's rules make: listed as the overlay's sources too,
# they are there before it compiles. Without it the compile finds no ground00.h.
#? saturn.cmake doesn't make an overlay wait for the program's assets (seen here, #703).
foreach(_model IN LISTS _models)
	target_sources(function_order_overlay_overlay_DRAW PRIVATE
		"${CMAKE_CURRENT_BINARY_DIR}/function_order_overlay.assets/${_model}.h")
endforeach()
