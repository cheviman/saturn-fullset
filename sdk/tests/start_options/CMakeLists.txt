# Name:         CMakeLists.txt
# Description:  The test of Janus's start's description (#583): one disc for each description main.c has, one on
#               libsgl's, and bios, for what the BIOS left. sdk/tests/start_options.py configures it, runs the discs
#               with --sci-out (bios with --dump) and checks each line against the description the disc was built with.
# Version:      0.2.0
# Created:      09-12-2026
# Modified:     09-12-2026
#               13-12-2026 (0.2.0: the control's sgl disc reads main's arguments from registers no start sets, #567)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/start_options -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(start_options LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The control (start_options.py --control default): every disc built with another description than its own, the
# described ones with none (libjanus.a's, Janus's own start), janus with given's (every field other than its default)
# and sgl without libsgl. start_options.py then must fail every check whose option the swap changed. The control's sgl
# also reads main's arguments where no start puts them (entry.sx's START_OPTIONS_ARGS_UNSET, #567): libsgl's start
# jumped to main with r4 and r5 unset before #583, and the args check must fail on that.
option(START_OPTIONS_CONTROL "the control: each disc with another description than its own" OFF)

# One IP for every disc: what the BIOS leaves follows the IP (#260, sgl_system's bios disc).
set(_title "SATURN-FULLSET START OPTIONS")

# main.c's DESCRIPTION_*
set(_none 0)
set(_given 1)
set(_started_bios 2)
set(_left_janus 3)

# -Werror at the compile and at the link, as main_args (#499): the link is where LTO sees main.c's sys_start beside
# init.o's reads.
function(_start_options_disc name description)
	saturn_add_disc(start_options_${name} SOURCES main.c entry.sx ${ARGN} IP_TITLE "${_title}")
	target_compile_options(start_options_${name} PRIVATE -Werror)
	target_link_options(start_options_${name} PRIVATE -Werror)
	target_compile_definitions(start_options_${name} PRIVATE START_OPTIONS_DESCRIPTION=${description})
endfunction()

if(START_OPTIONS_CONTROL)
	_start_options_disc(janus ${_given})
	_start_options_disc(given ${_none})
	_start_options_disc(started_bios ${_none})
	_start_options_disc(left_janus ${_none})
	_start_options_disc(sgl ${_none})
	target_compile_definitions(start_options_sgl PRIVATE START_OPTIONS_ARGS_UNSET)
else()
	_start_options_disc(janus ${_none})
	_start_options_disc(given ${_given})
	_start_options_disc(started_bios ${_started_bios})
	_start_options_disc(left_janus ${_left_janus})
	# libsgl.a's description (libsgl's start.c), which the link takes before libjanus.a's (sgl-main.specs)
	_start_options_disc(sgl ${_none} LIBRARIES sgl)
endif()

# bios: no start file, no Janus (sgl_system's pre.sx: every interrupt masked, then a loop), only janus.specs' compile
# and janus.x. Its dump is color RAM and VDP1 VRAM as the BIOS left them at the program's first instruction.
saturn_add_disc(start_options_bios
	SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../sgl_system/pre.sx"
	SPECS janus.specs
	IP_TITLE "${_title}"
)
