# Name:         CMakeLists.txt
# Description:  The disc's files test's project (#195): an SH-2 program that reads files the build put on the
#               disc with fopen, built twice: with sdk/tests/file/data as it is, and the control, with a copy whose
#               long file has one byte changed. sdk/tests/file.py configures it, runs both discs with --sci-out and
#               checks the lines the program prints. A third program names fopen and never calls it (#1220): file.py
#               reads its ELF with nm.
# Version:      0.2.0
# Created:      26-11-2026
# Modified:     30-12-2026 (0.2.0: file_named, #1220),
#               30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/file -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(file_read LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_long "sub folder/long-name.with.dots.json")

# The control's folder: the same files, the long one with its byte at LONG_ALTERED_OFFSET (main.c: past the
# bytes the other checks read, 2040-2060 and the first 100) changed to '#', so only "long bytes" may fail.
set(LONG_ALTERED_OFFSET 3000)
set(_control "${CMAKE_CURRENT_BINARY_DIR}/control/data")
file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/control")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/data" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/control")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/${_long}" _text)
string(SUBSTRING "${_text}" ${LONG_ALTERED_OFFSET} 1 _byte)
if(_byte STREQUAL "#")
	message(FATAL_ERROR "the long file already has '#' at ${LONG_ALTERED_OFFSET}: the control would change nothing")
endif()
math(EXPR _after "${LONG_ALTERED_OFFSET} + 1")
string(SUBSTRING "${_text}" 0 ${LONG_ALTERED_OFFSET} _head)
string(SUBSTRING "${_text}" ${_after} -1 _tail)
# file(CONFIGURE) and not file(WRITE): file(WRITE) ends the lines with CR LF on Windows, which made the copy 61
# bytes longer there. @ONLY with no @ in the text changes nothing else.
file(CONFIGURE OUTPUT "${_control}/${_long}" CONTENT "${_head}#${_tail}" @ONLY NEWLINE_STYLE UNIX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/${_long}")

foreach(_disc IN ITEMS file_read file_read_control)
	if(_disc STREQUAL "file_read")
		set(_folder "${CMAKE_CURRENT_SOURCE_DIR}/data")
	else()
		set(_folder "${_control}")
	endif()
	# The reference is the build's own long file, linked into the program on both discs.
	saturn_add_disc(${_disc}
		SOURCES main.c
		FOLDERS "${_folder}"
		BUILTIN_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/data/${_long}" long_json
		IP_TITLE "SATURN-FULLSET FILE"
	)
endforeach()

# Built and not run: what a program that only names fopen() carries (named.c).
saturn_add_disc(file_named
	SOURCES named.c
	IP_TITLE "SATURN-FULLSET FILE"
)
