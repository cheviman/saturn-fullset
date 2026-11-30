# Name:         CMakeLists.txt
# Description:  The disc region test project (#39): the same program on four discs whose IP_AREAS differ, J, U, E
#               and JUE. sdk/tests/region.py configures it, boots each disc with the JP, US and European BIOS, and
#               builds the control itself (the IP.BIN IP_AREAS U gave before #39).
# Version:      0.1.1
# Created:      25-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/region -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(region LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_areas IN ITEMS J U E JUE)
	string(TOLOWER "${_areas}" _name)
	saturn_add_disc(region_${_name}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET REGION ${_areas}"
		IP_AREAS ${_areas}
	)
endforeach()
