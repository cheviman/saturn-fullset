# Name:         CMakeLists.txt
# Description:  A file read in pieces in one trip of the drive (#1023): cd_ahead, and its controls: cd_ahead_plain, whose
#               pieces are a Play each, and cd_ahead_stale, whose trip doesn't end for the program's own Play.
#               sdk/tests/cd_ahead.py writes the files, builds and runs them.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/cd_ahead -B <build> -G <generator> --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DCD_AHEAD_FILES=<folder with FILE.BIN and OTHER.BIN>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_ahead LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${CD_AHEAD_FILES}/FILE.BIN" OR NOT EXISTS "${CD_AHEAD_FILES}/OTHER.BIN")
	message(FATAL_ERROR "CD_AHEAD_FILES is not a folder holding FILE.BIN and OTHER.BIN: sdk/tests/cd_ahead.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS cd_ahead cd_ahead_plain cd_ahead_stale)
	saturn_add_disc(${_disc}
		SOURCES main.c
		FILES "${CD_AHEAD_FILES}/FILE.BIN" "${CD_AHEAD_FILES}/OTHER.BIN"
		IP_TITLE "SATURN-FULLSET CD AHEAD"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(cd_ahead_plain PRIVATE CD_AHEAD_PLAIN)
target_compile_definitions(cd_ahead_stale PRIVATE CD_AHEAD_STALE)
