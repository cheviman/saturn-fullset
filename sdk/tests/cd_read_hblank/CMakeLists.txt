# Name:         CMakeLists.txt
# Description:  What a background read's ticks hold an H-blank-in handler (#996): cd_read_hblank times every line's
#               handler with no read and during one. cd_read_hblank_old is the control, whose ticks run at VBLANK-OUT's
#               level, whatever they stopped, as they did before. sdk/tests/cd_read_hblank.py builds and runs both.
# Version:      0.1.1
# Created:      24-12-2026
# Modified:     29-12-2026 (0.1.1: the discs hold the 200 sectors main.c reads)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cd_read_hblank LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# What fills the discs: main.c reads 200 sectors from the disc's 16th on, whatever they hold, and a disc with the program
# alone ends at its 62nd, where the read waits for ever.
string(REPEAT "cd_read_hblank.\n" 32768 _fill)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN" CONTENT "${_fill}" @ONLY NEWLINE_STYLE UNIX)

saturn_add_disc(cd_read_hblank
	SOURCES main.c
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ HBLANK"
)
target_compile_options(cd_read_hblank PRIVATE -Werror)

# The control's cd-block_read.c, made from the real one at configure time (tests/jobs) and linked in place of the
# library's: a file without one of the lines stops the configure.
set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_read_source "${_cd_block}/cd-block_read.c")
file(READ "${_read_source}" _read)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_read_source}")
function(_old line instead)
	string(FIND "${_read}" "${line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "cd_read_hblank_old: ${_read_source} has no '${line}' to change")
	endif()
	string(REPLACE "${line}" "${instead}" _changed "${_read}")
	set(_read "${_changed}" PARENT_SCOPE)
endfunction()
# _steps()'s level, and a tick that stopped another handler put off
_old("	uint32_t next = STEP_NOW;"
	"	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_OUT);

	uint32_t next = STEP_NOW;")
_old("#define HELD_TRIES		25" "#define HELD_TRIES		0")
# _copy_cpu()'s level, copy_level whatever the tick stopped
_old("(_config.copy_level > _e.under) ? _config.copy_level : _e.under" "_config.copy_level")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c" CONTENT "${_read}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(cd_read_hblank_old
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/cd-block_read_old.c"
	FILES "${CMAKE_CURRENT_BINARY_DIR}/FILL.BIN"
	IP_TITLE "SATURN-FULLSET CD READ HBLANK OLD"
)
target_compile_definitions(cd_read_hblank_old PRIVATE CD_READ_HBLANK_OLD)
# cd-block_read.c includes libjanus's internal headers
target_include_directories(cd_read_hblank_old PRIVATE "${_cd_block}" "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
	"${SATURN_SDK}/janus/libjanus/scu/bus/cpu" "${SATURN_SDK}/janus/libjanus/scu")
