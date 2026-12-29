# Name:         CMakeLists.txt
# Description:  mic3d/bones.h on a console (#1162, main.c): mic3d_bones, and its control, mic3d_bones_control, with a bones.c
#               whose split is the other way round, which the check must see. mic3d_bones.py --disc runs them and compares what they draw with the PC's.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

function(bones_disc name)
	saturn_add_disc(${name}
		SOURCES main.c figure.c ${ARGN}
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET BONES"
	)
endfunction()

bones_disc(mic3d_bones)

set(_bones_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/bones.c")
set(_bones_line "(mean > split) ? chains_behind")
file(READ "${_bones_source}" _bones)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_bones_source}")
string(FIND "${_bones}" "${_bones_line}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_bones_control: ${_bones_source} has no '${_bones_line}' to change")
endif()
string(REPLACE "${_bones_line}" "(mean < split) ? chains_behind" _bones "${_bones}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/mic3d_bones_control.c" CONTENT "${_bones}" @ONLY NEWLINE_STYLE UNIX)
bones_disc(mic3d_bones_control "${CMAKE_CURRENT_BINARY_DIR}/mic3d_bones_control.c")
target_include_directories(mic3d_bones_control PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
