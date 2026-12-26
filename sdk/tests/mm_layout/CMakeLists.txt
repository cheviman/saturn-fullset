# Name:         CMakeLists.txt
# Description:  mm_layout_test: mm/mm_layout.h, the contract a reader outside the program reads Janus's heaps by,
#               against tlsf.c and the allocators' variables (cheviman/saturn-chevoz#263).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/mm_layout -B build/mm_layout
#   cmake --build build/mm_layout --config Release
#   ctest --test-dir build/mm_layout -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(mm_layout_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")

# mm_layout_test.c includes tlsf.c, for its static structures. sdk/tests/mm's host/ has the sys/cdefs.h that stands
# in for Janus's.
add_executable(mm_layout_test mm_layout_test.c)
target_include_directories(mm_layout_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${LIBJANUS}/kernel/mm"
	"${LIBJANUS}/kernel")
if(MSVC)
	target_compile_options(mm_layout_test PRIVATE /W3 /WX /wd4146 /utf-8)
	target_compile_definitions(mm_layout_test PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_options(mm_layout_test PRIVATE -Wall -Wextra -Werror -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME mm_layout_test COMMAND mm_layout_test "${LIBJANUS}")
# The controls: a walk a word late and a name that isn't defined must fail it.
add_test(NAME mm_layout_test_control_walk COMMAND mm_layout_test "${LIBJANUS}" --control walk)
add_test(NAME mm_layout_test_control_symbol COMMAND mm_layout_test "${LIBJANUS}" --control symbol)
set_tests_properties(mm_layout_test_control_walk mm_layout_test_control_symbol PROPERTIES WILL_FAIL TRUE)
