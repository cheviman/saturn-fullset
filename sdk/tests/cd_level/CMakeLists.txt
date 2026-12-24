# Name:         CMakeLists.txt
# Description:  The test of the CD's sound level measured by the SCSP's DSP (#1005): a disc with five audio tracks that
#               reads their levels, and its control, the same without the meter. sdk/tests/cd_level.py writes the tracks,
#               configures it, runs both and checks them.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/cdda is: the driver needs the 68000's toolchain, which the SDK's own build doesn't.
#   cmake -S sdk/tests/cd_level -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF "-DCD_LEVEL_TRACKS=<file>;<file>..."

cmake_minimum_required(VERSION 3.21)
project(cd_level LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CD_LEVEL_TRACKS)
	message(FATAL_ERROR "CD_LEVEL_TRACKS is not set: the audio tracks' files (cd_level.py writes them)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS cd_level cd_level_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		AUDIO_TRACKS ${CD_LEVEL_TRACKS}
		IP_TITLE "SATURN-FULLSET CD LEVEL"
	)
	saturn_add_sound_driver(${_disc})
endforeach()
# The control: the meter never started, so its sound is the reference and its program has none of it.
target_compile_definitions(cd_level_control PRIVATE CD_LEVEL_CONTROL=1)
