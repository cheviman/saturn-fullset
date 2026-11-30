# Name:         CMakeLists.txt
# Description:  libsgl's events and work memory test (#16): one disc for each scenario of spec/sgl/event.md's records
#               (s0, s0_nofill and s1 to s17); sgl_events.py builds this project, runs each disc with --sci-out and
#               --dump, makes the control from the s2 disc, and compares the lines with event.md.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_events LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# s0_nofill: s0 without the A5 pattern (event.md, "What slInitSystem and the frames leave in the lists").
set(_scenarios "s0_nofill:0:0")
foreach(_n RANGE 0 17)
	list(APPEND _scenarios "s${_n}:${_n}:1")
endforeach()

foreach(_scenario IN LISTS _scenarios)
	string(REPLACE ":" ";" _fields "${_scenario}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _number)
	list(GET _fields 2 _fill)
	saturn_add_disc(sgl_events_${_name}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL EVENTS"
	)
	target_compile_definitions(sgl_events_${_name} PRIVATE TEST_SCENARIO=${_number} TEST_SCENARIO_FILL=${_fill})
endforeach()
