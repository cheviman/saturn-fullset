# Name:         CMakeLists.txt
# Description:  The lid opened or the disc taken out, seen with cd_block_status_last_get() (#1205): cd_lid_idle and
#               cd_lid_read see it within a second, cd_lid_stay, the control, never, and cd_lid_naive, the function
#               without its test of the report's bit, takes a command's answer for a report.
#               sdk/tests/cd_lid.py builds and runs them.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cd_lid LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# What the background read reads: 64 sectors from the disc's 16th on, whatever they hold.
string(REPEAT "cd_lid..........\n" 12288 _fill)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN" CONTENT "${_fill}" @ONLY NEWLINE_STYLE UNIX)

function(cd_lid_disc name disc)
	saturn_add_disc(${name}
		SOURCES main.c ${ARGN}
		FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
		IP_TITLE "SATURN-FULLSET CD LID"
	)
	target_compile_definitions(${name} PRIVATE CD_LID_DISC=CD_LID_${disc})
	target_compile_options(${name} PRIVATE -Werror)
endfunction()

cd_lid_disc(cd_lid_idle IDLE)
cd_lid_disc(cd_lid_read READ)
cd_lid_disc(cd_lid_stay STAY)

# The control of the report's test: cd-block_execute.c made from the real one at configure time, without it, and linked
# in place of the library's. A file without the line stops the configure.
set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_execute_source "${_cd_block}/cd-block_execute.c")
set(_report "(status & CD_STATUS_PERI) == 0")
file(READ "${_execute_source}" _execute)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_execute_source}")
string(FIND "${_execute}" "${_report}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "cd_lid_naive: ${_execute_source} has no '${_report}' to change")
endif()
string(REPLACE "${_report}" "0" _execute "${_execute}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_execute_naive.c" CONTENT "${_execute}" @ONLY
	NEWLINE_STYLE UNIX)
cd_lid_disc(cd_lid_naive IDLE "${CMAKE_CURRENT_BINARY_DIR}/cd-block_execute_naive.c")
# cd-block_execute.c includes libjanus's internal headers
target_include_directories(cd_lid_naive PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu")
