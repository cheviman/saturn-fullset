# Name:         CMakeLists.txt
# Description:  menu_test: libmenu (menu.c, scroll_menu.c) and input.h's repeat built for the PC, with a scripted pad:
#               the rows a row callback is given, step by step, and the debug text of a menu that has none (#1166).
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/libmenu -B build/libmenu
#   cmake --build build/libmenu --config Release
#   ctest --test-dir build/libmenu -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(menu_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of the libraries, without touching the tree.
set(JANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus" CACHE PATH "janus folder the test builds")

add_executable(menu_test menu_test.c "${JANUS}/libmenu/menu.c" "${JANUS}/libmenu/scroll_menu.c")
# sdk/tests/mm's host/ has the sys/cdefs.h that stands in for Janus's (it says why).
target_include_directories(menu_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${JANUS}/libmenu"
	"${JANUS}/libjanus/kernel/input")
if(MSVC)
	target_compile_definitions(menu_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(menu_test PRIVATE /W3 /utf-8)
else()
	target_compile_options(menu_test PRIVATE -Wall -Wextra -Wno-unused-parameter -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME menu_test COMMAND menu_test)
# The control: one step's rows expected wrong must fail it.
add_test(NAME menu_test_control COMMAND menu_test --control)
set_tests_properties(menu_test_control PROPERTIES WILL_FAIL TRUE)
