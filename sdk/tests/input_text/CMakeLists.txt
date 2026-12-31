# Name:         CMakeLists.txt
# Description:  input_text_test: input.h's input_text_update built for the PC, over every KEY_* of smpc/peripheral.h
#               with and without Shift, Caps Lock and Num Lock, and the reports a keyboard can send (#1260).
# Version:      0.1.0
# Created:      31-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/input_text -B build/input_text
#   cmake --build build/input_text --config Release
#   ctest --test-dir build/input_text -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(input_text_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of the libraries, without touching the tree.
set(JANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus" CACHE PATH "janus folder the test builds")

# The key numbers are the SDK's own, taken from its header: the rest of that header is the Saturn's. keys.h also lists
# them by name, so the test can tell that its table leaves none out.
set(PERIPHERAL "${JANUS}/libjanus/scu/bus/cpu/smpc/smpc/peripheral.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PERIPHERAL}")
file(STRINGS "${PERIPHERAL}" key_lines REGEX "^#define KEY_[A-Z0-9_]+ ")
if(NOT key_lines)
	message(FATAL_ERROR "No KEY_* in ${PERIPHERAL}")
endif()
set(keys "")
set(list "#define EVERY_KEY(X)")
foreach(line IN LISTS key_lines)
	string(APPEND keys "${line}\n")
	string(REGEX REPLACE "^#define (KEY_[A-Z0-9_]+) .*" "\\1" name "${line}")
	string(APPEND list " X(${name})")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/keys.h" CONTENT "${keys}${list}\n" @ONLY)

add_executable(input_text_test input_text_test.c "${JANUS}/libjanus/kernel/input/input_text.c")
# sdk/tests/mm's host/ has the sys/cdefs.h that stands in for Janus's (it says why).
target_include_directories(input_text_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_BINARY_DIR}/generated"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${JANUS}/libjanus/kernel/input")
if(MSVC)
	target_compile_definitions(input_text_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(input_text_test PRIVATE /W3 /utf-8)
else()
	target_compile_options(input_text_test PRIVATE -Wall -Wextra -Wno-unused-parameter -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME input_text_test COMMAND input_text_test)
# The control: one character expected wrong must fail it.
add_test(NAME input_text_test_control COMMAND input_text_test --control)
set_tests_properties(input_text_test_control PROPERTIES WILL_FAIL TRUE)
