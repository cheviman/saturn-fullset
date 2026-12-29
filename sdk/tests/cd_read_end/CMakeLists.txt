# Name:         CMakeLists.txt
# Description:  A background read past the end of the disc (#1179): cd_read_end reads up to the last sector of its own
#               disc, the program alone, and asks for ranges past it, which cd_read_start() must refuse. cd_read_end_old
#               is the control, with no refusal: the same ranges are taken and wait for ever.
#               cd_read_end_blind is the control of the blocking read with the display off (#1197): its bound counts
#               fields by TVSTAT's VBLANK alone, which stays 1 there. sdk/tests/cd_read_end.py builds and runs the three.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.0: cd_read_end_blind, #1197)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cd_read_end LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cd_read_end
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CD READ END"
)
target_compile_options(cd_read_end PRIVATE -Werror)

# The control's cd-block_read.c, made from the real one at configure time (tests/jobs) and linked in place of the
# library's: a file without the line stops the configure.
set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_read_source "${_cd_block}/cd-block_read.c")
set(_refused "return CD_READ_ERROR_RANGE;")
file(READ "${_read_source}" _read)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_read_source}")
string(FIND "${_read}" "${_refused}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "cd_read_end_old: ${_read_source} has no '${_refused}' to leave out")
endif()
string(REPLACE "${_refused}" "cpu_intc_mask_set(15); /* cd_read_end_old: taken (CMakeLists.txt) */" _read "${_read}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c" CONTENT "${_read}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(cd_read_end_old
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c"
	IP_TITLE "SATURN-FULLSET CD READ END OLD"
)
target_compile_definitions(cd_read_end_old PRIVATE CD_READ_END_OLD)
# cd-block_read.c includes libjanus's internal headers
target_include_directories(cd_read_end_old PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu" "${SATURN_SDK}/janus/libjanus/scu")

# The same for cd-block_init.c: the field's count without the V counter.
set(_init_source "${_cd_block}/cd-block_init.c")
set(_counted "vdp2_tvmd_vblank_get()")
file(READ "${_init_source}" _init)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_init_source}")
string(FIND "${_init}" "${_counted}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "cd_read_end_blind: ${_init_source} has no '${_counted}' to change")
endif()
string(REPLACE "${_counted}" "vdp2_tvmd_vblank_in()" _init "${_init}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_init_blind.c" CONTENT "${_init}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(cd_read_end_blind
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cd-block_init_blind.c"
	IP_TITLE "SATURN-FULLSET CD READ END BLIND"
)
target_compile_definitions(cd_read_end_blind PRIVATE CD_READ_END_BLIND)
target_include_directories(cd_read_end_blind PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu" "${SATURN_SDK}/janus/libjanus/scu")
