# Name:         CMakeLists.txt
# Description:  unpack_test: libbcl's LZSA2, PRS, LZ77 and Huffman decompressors built for the PC, over streams at random and
#               damaged blocks, against what they gave before #942.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/unpack -B build/unpack
#   cmake --build build/unpack --config Release
#   ctest --test-dir build/unpack -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(unpack_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of libbcl: the one from before gives the references.
set(LIBBCL "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libbcl" CACHE PATH "libbcl folder the test builds")

add_executable(unpack_test unpack_test.c
	"${LIBBCL}/huffman.c" "${LIBBCL}/lz.c" "${LIBBCL}/prs.c" "${LIBBCL}/lzsa/expand_block_v2.c")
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
