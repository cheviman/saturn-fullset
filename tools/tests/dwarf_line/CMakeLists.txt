# Name:         CMakeLists.txt
# Description:  dwarf_line_test: satsym's path_absolute (tools/sym/dwarf_line.c) on names that end where the readable
#               memory ends (#916)
# Version:      0.1.0
# Created:      24-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the tools' build:
#   cmake -S tools/tests/dwarf_line -B build/dwarf_line
#   cmake --build build/dwarf_line --config Release
#   ctest --test-dir build/dwarf_line -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(dwarf_line_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(dwarf_line_test dwarf_line_test.c)
target_include_directories(dwarf_line_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../sym")
if(MSVC)
	target_compile_options(dwarf_line_test PRIVATE /W4 /utf-8)
	target_compile_definitions(dwarf_line_test PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_options(dwarf_line_test PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME dwarf_line_test COMMAND dwarf_line_test)
# The control: path_absolute as it was before #916 reads past the empty name, and must be caught.
add_test(NAME dwarf_line_test_control COMMAND dwarf_line_test --control)
set_tests_properties(dwarf_line_test_control PROPERTIES WILL_FAIL TRUE)
