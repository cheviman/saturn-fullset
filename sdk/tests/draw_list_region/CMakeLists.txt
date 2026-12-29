# Name:         CMakeLists.txt
# Description:  The frames' region test (#1183): a list and a run of two parts, 200 and 1,300 tables by turns, written by
#               the program at table 0 (draw_list_region_hand), with the run in two fixed places (_places) and sharing a
#               region of 1,600 tables with the list (_shared). draw_list_region.py checks that every picture is one
#               whole list and that the shared region keeps the rate of the fixed places. The control is _shared with a
#               draw_list that takes the region's top end as its bottom one.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

get_filename_component(_region_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set(_region_line "_frames.top ? (_frames.first + _frames.size - used - count) :")
file(READ "${_region_source}" _region)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_region_source}")
string(FIND "${_region}" "${_region_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "draw_list_region_control: ${_region_source} has no '${_region_line}' to change")
endif()
# The top end taken as the bottom one: the two frames of the region lie on each other.
string(REPLACE "${_region_line}" "_frames.top ? (_frames.first + used) :" _region "${_region}")
# And a place that isn't free taken all the same.
set(_region_free "if (_frames_free(at, count)) {")
string(FIND "${_region}" "${_region_free}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "draw_list_region_control: ${_region_source} has no '${_region_free}' to change")
endif()
string(REPLACE "${_region_free}" "if (at != 0) {" _region "${_region}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/draw_list_region_control.c" CONTENT "${_region}" @ONLY NEWLINE_STYLE UNIX)

foreach(_way HAND PLACES SHARED CONTROL)
	string(TOLOWER "draw_list_region_${_way}" _name)
	set(_sources main.c)
	if(_way STREQUAL "CONTROL")
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/draw_list_region_control.c")
	endif()
	saturn_add_disc(${_name}
		SOURCES ${_sources}
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DRAW LIST REGION ${_way}"
	)
	if(_way STREQUAL "CONTROL")
		target_compile_definitions(${_name} PRIVATE REGION_SHARED)
		target_include_directories(${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
	else()
		target_compile_definitions(${_name} PRIVATE REGION_${_way})
	endif()
endforeach()
