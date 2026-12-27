# Name:         CMakeLists.txt
# Description:  rollback_test (#47): libnet's rollback with the two-console Pong's rules, two ends and a network that lags,
#               loses and repeats; and the controls, a rule of either broken, each of which must fail.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/rollback -B build/rollback
#   cmake --build build/rollback --config Release
#   ctest --test-dir build/rollback -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(rollback_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(NET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libnet")
set(PONG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/net_pong")

# A Saturn program reads it as <net/rollback.h>.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/include/net/rollback.h"
	CONTENT "#include \"${NET_DIR}/rollback.h\"\n" @ONLY NEWLINE_STYLE UNIX)

function(add_rollback_test name)
	add_executable(${name} rollback_test.c ${ARGN})
	target_include_directories(${name} PRIVATE "${NET_DIR}" "${PONG_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/include")
	if(MSVC)
		target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
		target_compile_options(${name} PRIVATE /utf-8)
	endif()
	if(NOT name STREQUAL "rollback_test")
	elseif(MSVC)
		target_compile_options(${name} PRIVATE /W4 /WX)
	else()
		target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
	endif()
endfunction()

enable_testing()

add_rollback_test(rollback_test "${NET_DIR}/rollback.c" "${PONG_DIR}/match.c")
add_test(NAME rollback_test COMMAND rollback_test)

# One rule broken: name, file, the case that must fail, text, what takes its place. It passes when the run says that this
# case failed.
function(add_source_control name file case from to)
	set(sources "${NET_DIR}/rollback.c" "${PONG_DIR}/match.c")
	set(original ${sources})
	list(FILTER original INCLUDE REGEX "/${file}$")
	list(REMOVE_ITEM sources ${original})
	file(READ "${original}" source)
	string(FIND "${source}" "${from}" place)
	if(place EQUAL -1)
		message(FATAL_ERROR "control ${name}: ${file} doesn't have \"${from}\"")
	endif()
	string(REPLACE "${from}" "${to}" source "${source}")
	set(copy "${CMAKE_CURRENT_BINARY_DIR}/${name}/${file}")
	file(CONFIGURE OUTPUT "${copy}" CONTENT "${source}" @ONLY NEWLINE_STYLE UNIX)
	add_rollback_test(broken_${name} ${sources} "${copy}")
	add_test(NAME control_${name} COMMAND broken_${name})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL ${case}:")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
endfunction()

# A piece of the state left out of what is saved: the game's own mistake to make.
add_source_control(state_left_out match.c lag "regions[1].size = sizeof(match->score)" "regions[1].size = 0")
add_source_control(state_cut match.c lag "regions[0].size = sizeof(match->court)" "regions[0].size = sizeof(match->court) - 4")
# rollback's rules.
add_source_control(never_back rollback.c lag "if (r->wrong == FRAME_NONE) {" "if (true) {")
add_source_control(guess_unread rollback.c lag "(inputs[frame & INPUTS_MASK] != input)" "false")
add_source_control(no_load rollback.c lag "	_state_load(r, from);" "")
add_source_control(newest_alone rollback.c "lost and repeated" "	const uint32_t count = end - r->acked;" "	r->acked = end - 1;
	const uint32_t count = 1;")
add_source_control(no_limit rollback.c cut "const bool late = " "const bool late = (r->frame > 1700) ? false : ")
add_source_control(no_leading rollback.c "one faster" "(r->lead >= LEAD_LIMIT)" "false")
add_source_control(sum_unread rollback.c unruly "(r->checks[i] != sum)" "false")
