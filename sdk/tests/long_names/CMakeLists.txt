# Name:         CMakeLists.txt
# Description:  The full ISO 9660 names test's project (#248): an SH-2 program that lists its disc's data folder
#               through the primary volume and opens its files with fopen, built twice: long_names, with
#               ISO9660_FULL_NAMES and the data folder of SaturnRingLib's sample "VDP2 - RBG0 Rotation
#               Parameters" by its names, and the control long_names_level1, in Level 1, without
#               testgrass2.aseprite (Level 1 has no name for it apart from testgrass.aseprite's).
#               sdk/tests/long_names.py configures it, runs both discs with --sci-out and checks the lines.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/long_names -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(long_names LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The sample's data folder (SaturnRingLib 796552f, Samples/VDP2 - RBG0 Rotation Parameters/cd/data) by its names;
# each file holds its own name and a newline, written here so no case or line ending depends on a checkout.
set(_files CLOUDS.bin GROUND.bin TILE.bin testgrass.aseprite testgrass2.aseprite overworld_tileset_grass.aseprite)
set(_full "${CMAKE_CURRENT_BINARY_DIR}/full/data")
set(_level1 "${CMAKE_CURRENT_BINARY_DIR}/level1/data")
file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/full" "${CMAKE_CURRENT_BINARY_DIR}/level1")
foreach(_file IN LISTS _files)
	file(CONFIGURE OUTPUT "${_full}/${_file}" CONTENT "${_file}\n" @ONLY NEWLINE_STYLE UNIX)
	if(NOT _file STREQUAL "testgrass2.aseprite")
		file(CONFIGURE OUTPUT "${_level1}/${_file}" CONTENT "${_file}\n" @ONLY NEWLINE_STYLE UNIX)
	endif()
endforeach()

saturn_add_disc(long_names
	SOURCES main.c
	FOLDERS "${_full}"
	ISO9660_FULL_NAMES
	IP_TITLE "SATURN-FULLSET LONG NAMES"
)
saturn_add_disc(long_names_level1
	SOURCES main.c
	FOLDERS "${_level1}"
	IP_TITLE "SATURN-FULLSET LONG NAMES"
)
