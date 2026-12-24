# Name:         CMakeLists.txt
# Description:  texture_cache_test: the 2D layer's cache of VDP1 textures (#904) built for the PC, and checked under
#               random workloads: no texture over another or outside its region, no kept texture evicted, no
#               failure that evicting could have avoided, the lists of gaps holding just the gaps there are, and no
#               more evictions nor failures than a best fit makes, but for a tenth (#968); and the adds from one end of
#               the region (#988) in the first run from it, evicting only what lies there. Its controls build copies
#               of the cache with each of those errors put in by hand, and each must be caught by its own check.
# Version:      0.3.1
# Created:      21-12-2026
# Modified:     23-12-2026 (0.3.1: control_overlap by the test's short_gap, #988);
#               23-12-2026 (0.3.0: the six controls of texture_cache_add_end, #988);
#               23-12-2026 (0.2.1: control_overlap by "compare", #979);
#               21-12-2026 (0.2.0: the gap lists' control and the comparison's, #968)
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
# to catch, and the output of the test that has the check, run alone, must name it. A line that is no longer in the
# source stops the configure, so a control never passes by changing nothing.
set(_cache_source "${LIBLAYER2D}/texture_cache.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cache_source}")
file(READ "${_cache_source}" _cache_text)

function(texture_cache_control name test from to caught)
	string(FIND "${_cache_text}" "${from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "control ${name}: the line it changes is not in ${_cache_source}: ${from}")
	endif()
	string(REPLACE "${from}" "${to}" _changed "${_cache_text}")
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/control_${name}/texture_cache.c")
	file(WRITE "${_copy}" "${_changed}")
	texture_cache_executable(texture_cache_control_${name} "${_copy}")
	add_test(NAME control_${name} COMMAND texture_cache_control_${name} ${test})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "${caught}")
endfunction()

# A texture used by the frame before is taken as evictable.
texture_cache_control(kept random
	"return (cache->frame - e->used_at) < cache->kept_frames;"
	"return (cache->frame - e->used_at) < (cache->kept_frames - 1);"
	"FAIL [^\n]*kept texture evicted")
# A gap one unit short is taken as fitting, so a texture lies over the next or past the region's end. By the case made
# for it, where a record is free: in the random workloads the add may find that gap with every record kept, and then it
# places nothing and counts a failure for its record that is one for room, which the counts' check sees first.
texture_cache_control(overlap short_gap
	"if (_gap_above(cache, i) >= bytes) {"
	"if ((_gap_above(cache, i) + TEXTURE_CACHE_UNIT) >= bytes) {"
	"FAIL short_gap: overlaps")
# No eviction for room: an add fails whenever no gap fits as things stand.
texture_cache_control(avoidable random
	"if (!fits && !_room_reachable(cache, bytes)) {"
	"if (!fits || !_room_reachable(cache, bytes)) {"
	"FAIL [^\n]*avoidable failure")
# What a new texture leaves of its gap is put in no list.
texture_cache_control(books random
	"_gap_link(cache, high ? below : i, gap - bytes);"
	"_gap_link(cache, i, 0);"
	"FAIL [^\n]*gap list")
# Each eviction counted twice, so the comparison reads twice the evictions of the same placement.
texture_cache_control(compare compare
	"cache->evictions++;"
	"cache->evictions += 2;"
	"FAIL compare: [^\n]*evictions, and a best fit makes")

# texture_cache_add_end's (#988). The first is the control "kept" again, by the test whose textures come from the ends.
texture_cache_control(end_kept random_ends
	"return (cache->frame - e->used_at) < cache->kept_frames;"
	"return (cache->frame - e->used_at) < (cache->kept_frames - 1);"
	"FAIL random_ends: kept texture evicted")
# Every texture ends a run, evictable or not, so only a gap can hold the new one: the case the add was made for fails.
texture_cache_control(end_run kinds
	"if (_kept(cache, &records[i])) {\n\t\t\tkept = i;"
	"if (i != NONE) {\n\t\t\tkept = i;"
	"FAIL kinds: avoidable failure")
# From the high end, the texture that ends where the new one starts is evicted too.
texture_cache_control(end_needless kinds
	"(_end_of(&records[i]) > (top - bytes))"
	"(_end_of(&records[i]) >= (top - bytes))"
	"FAIL kinds: needless eviction")
# From the high end, the texture is put at the low side of its gap.
texture_cache_control(end_side ends
	"e->vram = high ? (bottom + (gap - bytes)) : bottom;"
	"e->vram = bottom;"
	"FAIL ends: wrong place")
# What a texture leaves of its gap is always put above it: from the high end it is below.
texture_cache_control(end_books random_ends
	"_gap_link(cache, high ? below : i, gap - bytes);"
	"_gap_link(cache, i, gap - bytes);"
	"FAIL random_ends: (start gap|gap list)")
# The highest texture leaves the cache and stays its highest. By the test without ends, where nothing starts from it:
# the books are then wrong in that alone, and the check on them is the one that says so.
texture_cache_control(end_highest random
	"cache->highest = lower;"
	"(void)lower;"
	"FAIL random: VRAM order: the cache's highest")
