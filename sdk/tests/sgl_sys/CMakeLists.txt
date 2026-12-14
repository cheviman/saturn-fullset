# Name:         CMakeLists.txt
# Description:  SYS_CheckTrack's and SYS_Exit's test (#561): three discs on libsgl, each with a data track and one
#               audio track, SGL_SYS_TRACK (track 2): sgl_sys_there checks track 2, sgl_sys_absent track 5, sgl_sys_exit
#               calls SYS_Exit(0). sdk/tests/sgl_sys.py writes the track, configures this and runs them.
#               SGL_SYS_CONTROL builds sgl_sys_absent as the control: the cue alone, which returns.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_sys -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DSGL_SYS_TRACK=<file>

cmake_minimum_required(VERSION 3.21)
project(sgl_sys LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT SGL_SYS_TRACK)
	message(FATAL_ERROR "SGL_SYS_TRACK is not set: the audio track's file (sgl_sys.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(SGL_SYS_CONTROL "the control: sgl_sys_absent cues track 5 and returns" OFF)

set(_cases 1 sgl_sys_there 2 sgl_sys_absent 3 sgl_sys_exit)
while(_cases)
	list(POP_FRONT _cases _case _disc)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		AUDIO_TRACKS "${SGL_SYS_TRACK}"
		IP_TITLE "SATURN-FULLSET SGL SYS"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE SGL_SYS_CASE=${_case})
	if(SGL_SYS_CONTROL)
		target_compile_definitions(${_disc} PRIVATE SGL_SYS_CONTROL)
	endif()
endwhile()
