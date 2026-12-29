# Name:         CMakeLists.txt
# Description:  A background read whose struct goes away (#994): cd_read_wait reads the disc's own first sectors from
#               functions with the read on their stack, and lets go of it with cd_read_wait() and cd_read_release().
#               cd_read_wait_old is the control: the wait programs wrote by themselves, cd_read_cancel() alone, and an
#               engine that holds a read taken back until its next command. sdk/tests/cd_read_wait.py builds and runs
#               both.
# Version:      0.1.1
# Created:      24-12-2026
# Modified:     29-12-2026 (0.1.1: the discs hold the 200 sectors main.c reads, #1179)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cd_read_wait LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# What fills the discs: main.c reads 200 sectors from the disc's 16th on, whatever they hold, and a disc with the program
# alone ends before them, where cd_read_start() refuses the range (#1179).
string(REPEAT "cd_read_wait...\n" 32768 _fill)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN" CONTENT "${_fill}" @ONLY NEWLINE_STYLE UNIX)

saturn_add_disc(cd_read_wait
	SOURCES main.c
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ WAIT"
)
target_compile_options(cd_read_wait PRIVATE -Werror)

# The control's cd-block_read.c, made from the real one at configure time (tests/jobs) and linked in place of the
# library's: a file without the line stops the configure.
set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_read_source "${_cd_block}/cd-block_read.c")
set(_gone "_e.read = &_gone;")
file(READ "${_read_source}" _read)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_read_source}")
string(FIND "${_read}" "${_gone}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "cd_read_wait_old: ${_read_source} has no '${_gone}' to leave out")
endif()
string(REPLACE "${_gone}" "(void)_gone; /* cd_read_wait_old: left out (CMakeLists.txt) */" _read "${_read}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c" CONTENT "${_read}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(cd_read_wait_old
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c"
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ WAIT OLD"
)
target_compile_definitions(cd_read_wait_old PRIVATE CD_READ_WAIT_OLD)
# cd-block_read.c includes libjanus's internal headers
target_include_directories(cd_read_wait_old PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu" "${SATURN_SDK}/janus/libjanus/scu")
