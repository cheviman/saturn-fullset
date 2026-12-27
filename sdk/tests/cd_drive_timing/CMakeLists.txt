# Name:         CMakeLists.txt
# Description:  The CD drive timing disc (cheviman/saturn-chevoz#330, cheviman/saturn-chevoz#333).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_drive_timing -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_drive_timing LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# 12 MB, about 6,000 sectors: the data track long enough for a seek 4139 sectors back from its end.
set(_filler "${CMAKE_CURRENT_BINARY_DIR}/FILLER.BIN")
if(NOT EXISTS "${_filler}")
	string(REPEAT "0123456789ABCDEF" 65536 _megabyte)
	file(WRITE "${_filler}" "")
	foreach(_i RANGE 1 12)
		file(APPEND "${_filler}" "${_megabyte}")
	endforeach()
endif()

saturn_add_disc(cd_drive_timing
	SOURCES main.c
	FILES "${_filler}"
	IP_TITLE "SATURN-FULLSET CD TIMING"
)
