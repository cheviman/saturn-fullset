# Name:         CMakeLists.txt
# Description:  sprite_vram_test: the 2D layer's VDP1 VRAM placement (#121) built for the PC with Janus's memb,
#               and checked against the hardware's rules: every character, lookup table and Gouraud table
#               aligned as its command table field counts it, inside its region, and never one over another.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/sprite_vram -B build/sprite_vram
#   cmake --build build/sprite_vram --config Release
#   ctest --test-dir build/sprite_vram -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(sprite_vram_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Cache variables so a check can point the test at a draft of the test itself or of the layer, without
# touching the tree.
set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
set(LIBLAYER2D "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d" CACHE PATH "liblayer2d folder the test builds")
set(SPRITE_VRAM_TEST_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/sprite_vram_test.c" CACHE FILEPATH "The test's source")

add_executable(sprite_vram_test
	"${SPRITE_VRAM_TEST_SOURCE}"
	"${LIBLAYER2D}/vram_pool.c"
	"${LIBLAYER2D}/sprite_vram.c"
	"${LIBJANUS}/kernel/mm/memb.c"
	"${LIBJANUS}/kernel/mm/memb-internal.c")
# host/ first: its internal.h, vdp.h, vdp1/vram.h and sys/dma-queue.h stand in for Janus's (each says why),
# then mm's host/ for sys/cdefs.h (it says why). Janus's libc folder is never on the path.
target_include_directories(sprite_vram_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${LIBLAYER2D}"
	"${LIBJANUS}/kernel"
	"${LIBJANUS}/kernel/mm"
	"${LIBJANUS}/gamemath")
# Only the test's and the layer's own files get our warnings, as in mm_test: Janus's memb is built as it is.
set(_ours "${SPRITE_VRAM_TEST_SOURCE}" "${LIBLAYER2D}/vram_pool.c" "${LIBLAYER2D}/sprite_vram.c")
if(MSVC)
	target_compile_definitions(sprite_vram_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(${_ours} PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(${_ours} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline.
	target_compile_options(sprite_vram_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME sprite_vram_test COMMAND sprite_vram_test)
