# Name:         CMakeLists.txt
# Description:  texture_set_test: libmic3d's texture sets (#700) built for the PC with liblayer2d's texture_cache, and
#               checked frame by frame: each list's textures read from where it says, the order they are evicted in, the
#               cap on what a frame loads, and which give their places when a frame's don't fit. Its controls build
#               copies of the set with one line changed, and each must be caught by its own check.
# Version:      0.2.0
# Created:      24-12-2026
# Modified:     31-12-2026 (0.2.0: loads that wait in the DMA queue and their controls, #1264)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/texture_set -B build/texture_set
#   cmake --build build/texture_set --config Release
#   ctest --test-dir build/texture_set -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(texture_set_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# The asserts are part of what is checked
string(REGEX REPLACE "[/-]DNDEBUG" "" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")

set(_janus "${CMAKE_CURRENT_SOURCE_DIR}/../../janus")
set(_set_source "${_janus}/libmic3d/texture_set.c")

# host/ first: its mic3d/types.h stands in for libmic3d's, which brings in the SH-2's headers. ../mm/host gives the
# sys/cdefs.h every Janus header needs.
function(texture_set_executable target set_source)
	add_executable(${target} "${CMAKE_CURRENT_SOURCE_DIR}/texture_set_test.c" "${set_source}"
		"${_janus}/liblayer2d/texture_cache.c")
	target_include_directories(${target} PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/host"
		"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
		"${_janus}/liblayer2d"
		"${_janus}/libmic3d")
	if(MSVC)
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
		target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
	else()
		target_compile_options(${target} PRIVATE -Wall -Wextra -pedantic -Werror -U_FORTIFY_SOURCE)
	endif()
endfunction()

texture_set_executable(texture_set_test "${_set_source}")

enable_testing()
add_test(NAME texture_set_test COMMAND texture_set_test)

# The controls, as ../texture_cache's: a line that is no longer in the source stops the configure.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_set_source}")
file(READ "${_set_source}" _set_text)

function(texture_set_control name test from to caught)
	string(FIND "${_set_text}" "${from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "control ${name}: the line it changes is not in ${_set_source}: ${from}")
	endif()
	string(REPLACE "${from}" "${to}" _changed "${_set_text}")
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/control_${name}/texture_set.c")
	file(WRITE "${_copy}" "${_changed}")
	texture_set_executable(texture_set_control_${name} "${_copy}")
	add_test(NAME control_${name} COMMAND texture_set_control_${name} ${test})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "${caught}")
endfunction()

# A frame less is kept, so a load goes over what the VDP1 is drawing.
texture_set_control(kept random
	"config->records, config->count, kept_frames) != 0"
	"config->records, config->count, kept_frames - 1) != 0"
	"FAIL random: the last list's texture [0-9]+ is another texture's dots")
# Every texture is of one class: evicted and loaded in the order they were asked for.
texture_set_control(order evict
	"const uint32_t c = _class_get(entries[t].dots);"
	"const uint32_t c = _class_get(entries[t].dots) * 0;"
	"FAIL evict: eviction 0 wasn't of the least")
# The cap isn't counted.
texture_set_control(cap cap
	"uploaded = (size < (set->upload_max - uploaded)) ? (uploaded + size) : set->upload_max;"
	"uploaded = 0;"
	"FAIL cap: frame 0 loaded 5 textures, not 2")
# No texture gives its place.
texture_set_control(take take
	"entry->yields = set->kept_frames;"
	"entry->yields = 0;"
	"FAIL take: frame 13: texture 3 is whole")
# A texture takes another's place without a margin.
texture_set_control(margin take
	"(best_cost + (best_cost >> TEXTURE_SET_TAKE_SHIFT))"
	"best_cost"
	"FAIL take: frame 7: texture 3 is small")
# What a frame loads stays in the order it was loaded, the most dots first, so that one is evicted first.
texture_set_control(loaded evict
	"(stats->loaded != 0) && (c < end)"
	"false"
	"FAIL evict: eviction 0 wasn't of the least")
# A texture that isn't needed any more keeps its last place in the list.
texture_set_control(forgotten random
	"_small_use(set, t);\n\t\tentry->state = STATE_IDLE;"
	"entry->state = STATE_IDLE;"
	"FAIL random: texture [0-9]+ is (whole and nothing keeps it|another texture's dots)")
# A load left in the queue is taken as there at once (#1264).
texture_set_control(queued queued
	"held->user = __texture_set_queue_ticket(mark);"
	"held->user = 0; (void)mark;"
	"FAIL queued: frame 0: texture 0 is another texture's dots")
# And is taken as there the next time it is needed, sent or not.
texture_set_control(sent queued
	"if ((held->user != 0) && !__texture_set_queue_sent(held->user)) {"
	"if (false) {"
	"FAIL queued: frame 1: texture 0 is another texture's dots")
# The run asked for is one texture short of room.
texture_set_control(run settle
	"const uint32_t bytes = _units_bytes(set->sources[texture].size);"
	"const uint32_t bytes = _units_bytes(set->sources[texture].size) / 2;"
	"FAIL settle: ")
