# Name:         CMakeLists.txt
# Description:  The frames' test (#1182): a list that takes the VDP1 most of a field, written by the program at table 0
#               (draw_list_frames_hand) and by draw_list in a frames' region, in the variable interval (_two), the
#               automatic one (_auto) and changing with the VDP2 commit (_commit). draw_list_frames.py checks that every
#               picture is one whole list and that the region's take half the fields. The control is _two with a
#               draw_list whose every list goes to the same place, over the one being drawn.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

get_filename_component(_frames_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set(_frames_line "_frames.top ? (_frames.first + _frames.size - used - count) :")
file(READ "${_frames_source}" _frames)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_frames_source}")
string(FIND "${_frames}" "${_frames_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "draw_list_frames_control: ${_frames_source} has no '${_frames_line}' to change")
endif()
# The top end taken as the bottom one: the two frames of the region lie on each other.
string(REPLACE "${_frames_line}" "_frames.top ? (_frames.first + used) :" _frames "${_frames}")
# And a place that isn't free taken all the same.
set(_frames_free "if (_frames_free(at, count)) {")
string(FIND "${_frames}" "${_frames_free}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "draw_list_frames_control: ${_frames_source} has no '${_frames_free}' to change")
endif()
string(REPLACE "${_frames_free}" "if (at != 0) {" _frames "${_frames}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/draw_list_frames_control.c" CONTENT "${_frames}" @ONLY NEWLINE_STYLE UNIX)

foreach(_way HAND TWO AUTO COMMIT CONTROL)
	string(TOLOWER "draw_list_frames_${_way}" _name)
	set(_sources main.c)
	if(_way STREQUAL "CONTROL")
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/draw_list_frames_control.c")
	endif()
	saturn_add_disc(${_name}
		SOURCES ${_sources}
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DRAW LIST FRAMES ${_way}"
	)
	if(_way STREQUAL "CONTROL")
		target_compile_definitions(${_name} PRIVATE FRAMES_TWO)
		target_include_directories(${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
	else()
		target_compile_definitions(${_name} PRIVATE FRAMES_${_way})
	endif()
endforeach()
