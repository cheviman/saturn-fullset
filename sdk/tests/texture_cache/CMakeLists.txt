# Name:         CMakeLists.txt
# Description:  texture_cache_test: the 2D layer's cache of VDP1 textures (#904) built for the PC, and checked under
#               random workloads: no texture over another or outside its region, no kept texture evicted, no
#               failure that evicting could have avoided. Its controls build copies of the cache with each of those
#               three errors put in by hand, and each must be caught by its own check.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/texture_cache -B build/texture_cache
#   cmake --build build/texture_cache --config Release
#   ctest --test-dir build/texture_cache -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(texture_cache_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Cache variables so a check can point the test at a draft of the test itself or of the layer, without touching
# the tree.
set(LIBLAYER2D "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d" CACHE PATH "liblayer2d folder the test builds")
set(TEXTURE_CACHE_TEST_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/texture_cache_test.c" CACHE FILEPATH "The test's source")

# The cache builds alone, from the C library's headers and sys/cdefs.h, which mm's host/ gives (it says why);
# Janus's libc folder is never on the path.
function(texture_cache_executable target cache_source)
	add_executable(${target} "${TEXTURE_CACHE_TEST_SOURCE}" "${cache_source}")
	target_include_directories(${target} PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
		"${LIBLAYER2D}")
	# Only the test's and the layer's own files are built here, so both get our warnings.
	if(MSVC)
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
		target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
	else()
		target_compile_options(${target} PRIVATE -Wall -Wextra -pedantic -Werror -U_FORTIFY_SOURCE)
	endif()
endfunction()

texture_cache_executable(texture_cache_test "${LIBLAYER2D}/texture_cache.c")

enable_testing()
add_test(NAME texture_cache_test COMMAND texture_cache_test)

# The controls: a copy of texture_cache.c with one line changed, each the error one of the test's checks is there
# to catch, and the test's output must name that check. A line that is no longer in the source stops the
# configure, so a control never passes by changing nothing.
set(_cache_source "${LIBLAYER2D}/texture_cache.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cache_source}")
file(READ "${_cache_source}" _cache_text)

function(texture_cache_control name from to caught)
	string(FIND "${_cache_text}" "${from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "control ${name}: the line it changes is not in ${_cache_source}: ${from}")
	endif()
	string(REPLACE "${from}" "${to}" _changed "${_cache_text}")
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/control_${name}/texture_cache.c")
	file(WRITE "${_copy}" "${_changed}")
	texture_cache_executable(texture_cache_control_${name} "${_copy}")
	add_test(NAME control_${name} COMMAND texture_cache_control_${name} random)
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "${caught}")
endfunction()

# A texture used by the frame before is taken as evictable.
texture_cache_control(kept
	"return (cache->frame - e->used_at) < cache->kept_frames;"
	"return (cache->frame - e->used_at) < (cache->kept_frames - 1);"
	"FAIL [^\n]*kept texture evicted")
# A gap one unit short is taken as fitting, so a texture lies over the next or past the region's end.
texture_cache_control(overlap
	"const uint32_t gap = start - end;"
	"const uint32_t gap = start - end + 1;"
	"FAIL [^\n]*(overlaps|outside the region)")
# No eviction for room: an add fails whenever no gap fits as things stand.
texture_cache_control(avoidable
	"if (!fits && (reachable < units)) {"
	"if (!fits) {"
	"FAIL [^\n]*avoidable failure")
