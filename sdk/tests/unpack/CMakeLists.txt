# Name:         CMakeLists.txt
# Description:  unpack_test: libbcl's LZSA2, PRS, LZ77 and Huffman decompressors built for the PC, over streams at random and
#               damaged blocks, against what they gave before #942; and its LZ4 decoder against LZ4_decompress_safe()
#               (#950).
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     22-12-2026 (0.2.0: LZ4, #950); 21-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/unpack -B build/unpack
#   cmake --build build/unpack --config Release
#   ctest --test-dir build/unpack -C Release --output-on-failure
#
# With the Saturn's toolchain it is the discs of the SH-2's side, unpack and its control, unpack_control (main.c): LZ4
# alone. sdk/tests/unpack.py configures, runs and checks them; with UNPACK_CORPUS (the folder it writes corpus_lz4.h
# in) they also time LZ4_decompress_safe() beside bcl_lz4_decompress().

cmake_minimum_required(VERSION 3.21)
project(unpack_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(CMAKE_CROSSCOMPILING)
	enable_language(CXX ASM)
	if(NOT SATURN_SDK)
		message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
	endif()
	add_subdirectory("${SATURN_SDK}" sdk)

	set(LIBBCL "${SATURN_SDK}/janus/libbcl")
	foreach(disc unpack unpack_control)
		saturn_add_disc(${disc}
			SOURCES main.c "${LIBBCL}/lz4/lz4.c"
			LIBRARIES bcl
			IP_TITLE "SATURN-FULLSET UNPACK"
		)
		target_include_directories(${disc} PRIVATE "${LIBBCL}" "${CMAKE_CURRENT_SOURCE_DIR}")
		if(UNPACK_CORPUS)
			target_include_directories(${disc} PRIVATE "${UNPACK_CORPUS}")
			target_compile_definitions(${disc} PRIVATE UNPACK_CORPUS)
		endif()
	endforeach()
	target_compile_definitions(unpack_control PRIVATE UNPACK_CONTROL)
	# The reference as libbcl built it until #950, its copies lz4_copy.h's.
	set_source_files_properties("${LIBBCL}/lz4/lz4.c" PROPERTIES
		COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/lz4_copy.h")
	return()
endif()

set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of libbcl: the one from before gives the references.
set(LIBBCL "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libbcl" CACHE PATH "libbcl folder the test builds")

add_executable(unpack_test unpack_test.c
	"${LIBBCL}/huffman.c" "${LIBBCL}/lz.c" "${LIBBCL}/prs.c" "${LIBBCL}/lzsa/expand_block_v2.c"
	"${LIBBCL}/bcl_lz4.c" "${LIBBCL}/lz4/lz4.c")
# The reference as the SH-2 builds it: without the fast loop it has on the PC.
set_property(SOURCE "${LIBBCL}/lz4/lz4.c" APPEND PROPERTY COMPILE_DEFINITIONS LZ4_FAST_DEC_LOOP=0)
target_include_directories(unpack_test PRIVATE "${LIBBCL}" "${LIBBCL}/lzsa")
if(MSVC)
	target_compile_options(unpack_test PRIVATE /W3 /WX /utf-8)
else()
	target_compile_options(unpack_test PRIVATE -Wall -Wextra -Werror)
endif()

enable_testing()
add_test(NAME unpack_test COMMAND unpack_test)
# The control: one byte of one output must fail it.
add_test(NAME unpack_test_control COMMAND unpack_test --control)
set_tests_properties(unpack_test_control PROPERTIES WILL_FAIL TRUE)
add_test(NAME unpack_test_control_lz4 COMMAND unpack_test --control-lz4)
set_tests_properties(unpack_test_control_lz4 PROPERTIES WILL_FAIL TRUE)
