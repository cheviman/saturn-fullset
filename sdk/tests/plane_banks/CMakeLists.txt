# Name:         CMakeLists.txt
# Description:  plane_banks_test: the 2D layer's VDP2 banks and cycle patterns (#123) built for the PC, run
#               over every set of screens sdk/tests/layer2d/plane_banks.py lists, its answers checked by the
#               same script against the VDP2 manual's rules.
# Version:      0.1.1
# Created:      23-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/plane_banks -B build/plane_banks
#   cmake --build build/plane_banks --config Release
#   ctest --test-dir build/plane_banks -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(plane_banks_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

# Cache variables so a check can point the test at a draft of the layer, or at another copy of the rules,
# without touching the tree.
set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
set(LIBLAYER2D "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d" CACHE PATH "liblayer2d folder the test builds")
set(PLANE_BANKS_SOURCE "${LIBLAYER2D}/plane_banks.c" CACHE FILEPATH "The layer's plane_banks.c")
set(PLANE_BANKS_RULES "${CMAKE_CURRENT_SOURCE_DIR}/../layer2d/plane_banks.py" CACHE FILEPATH "The rules")

add_executable(plane_banks_test plane_banks_test.c "${PLANE_BANKS_SOURCE}")
# ../vdp2/host first: its assert.h leaves out the Saturn size checks Janus's vdp2/vram.h makes, and sends a
# failed assert to vdp2_test_assert_failed, which plane_banks_test.c defines as vdp2_test.c does (#190);
# ../mm/host gives the sys/cdefs.h every Janus header needs. Janus's libc folder is never on the path.
target_include_directories(plane_banks_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/../vdp2/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${LIBLAYER2D}"
	"${LIBJANUS}/kernel"
	"${LIBJANUS}/scu/bus/b/vdp"
	"${LIBJANUS}/gamemath")
if(MSVC)
	target_compile_definitions(plane_banks_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(plane_banks_test PRIVATE /W4 /WX /utf-8)
else()
	target_compile_options(plane_banks_test PRIVATE -Wall -Wextra -pedantic -Werror -U_FORTIFY_SOURCE)
endif()

# The pipeline (list, answer, check) in one Python step, so it needs no shell on any of the three systems.
enable_testing()
add_test(NAME plane_banks_test
	COMMAND "${Python3_EXECUTABLE}" "${PLANE_BANKS_RULES}" --run $<TARGET_FILE:plane_banks_test>)
