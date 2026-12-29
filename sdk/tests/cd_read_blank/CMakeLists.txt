# Name:         CMakeLists.txt
# Description:  A background read whose window always meets the V blank (#1207): cd_read_blank's two reads must end.
#               cd_read_blank_old is the control, whose starving rule doesn't see a sector waiting for the blank, as
#               before: the first read stops at 0 bytes. sdk/tests/cd_read_blank.py builds and runs both.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cd_read_blank LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# What fills the disc: main.c reads 11 sectors from the disc's 16th on, whatever they hold.
string(REPEAT "cd_read_blank..\n" 4096 _fill)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN" CONTENT "${_fill}" @ONLY NEWLINE_STYLE UNIX)

saturn_add_disc(cd_read_blank
	SOURCES main.c
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ BLANK"
)
target_compile_options(cd_read_blank PRIVATE -Werror)

# The control's cd-block_read.c, made from the real one at configure time (tests/jobs) and linked in place of the
# library's: a file without the line stops the configure.
set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_read_source "${_cd_block}/cd-block_read.c")
set(_blank "(_e.phase == PHASE_SLICE || _e.phase == PHASE_BLANK) && ")
file(READ "${_read_source}" _read)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_read_source}")
string(FIND "${_read}" "${_blank}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "cd_read_blank_old: ${_read_source} has no '${_blank}' to change")
endif()
string(REPLACE "${_blank}" "_e.phase == PHASE_SLICE && " _read "${_read}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c" CONTENT "${_read}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(cd_read_blank_old
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c"
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ BLANK OLD"
)
target_compile_definitions(cd_read_blank_old PRIVATE CD_READ_BLANK_OLD)
# cd-block_read.c includes libjanus's internal headers
target_include_directories(cd_read_blank_old PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu" "${SATURN_SDK}/janus/libjanus/scu")
