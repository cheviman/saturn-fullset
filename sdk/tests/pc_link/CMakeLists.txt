# Name:         CMakeLists.txt
# Description:  pc_link_test (#1076, #28): Janus's pc_link_core.c built for the PC and run against a client written from
#               docs/pc-link.md, over a line that changes, loses and cuts; and the controls: the test with copies of the core
#               that break one rule each. All of them must fail, each in the case that is about it.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/pc_link -B build/pc_link
#   cmake --build build/pc_link --config Release
#   ctest --test-dir build/pc_link -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(pc_link_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LINK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus/kernel/link")

function(add_pc_link_test name core)
	add_executable(${name} pc_link_test.c "${core}")
	# ../mm: its stand-in for Janus's sys/cdefs.h
	target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../mm/host" "${LINK_DIR}")
	target_compile_definitions(${name} PRIVATE PC_LINK_HOST)
	if(MSVC)
		target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
		target_compile_options(${name} PRIVATE /W4 /WX /utf-8)
	else()
		target_compile_options(${name} PRIVATE -Wall -Wextra -Werror -U_FORTIFY_SOURCE)
	endif()
endfunction()

enable_testing()

add_pc_link_test(pc_link_test "${LINK_DIR}/pc_link_core.c")
add_test(NAME pc_link_test COMMAND pc_link_test)

# The core with one rule broken: name, case that must fail, text, what takes its place. It passes when the run says
# that this case failed.
function(add_source_control name case from to)
	file(READ "${LINK_DIR}/pc_link_core.c" source)
	string(FIND "${source}" "${from}" place)
	if(place EQUAL -1)
		message(FATAL_ERROR "control ${name}: pc_link_core.c doesn't have \"${from}\"")
	endif()
	string(REPLACE "${from}" "${to}" source "${source}")
	set(copy "${CMAKE_CURRENT_BINARY_DIR}/${name}/pc_link_core.c")
	file(CONFIGURE OUTPUT "${copy}" CONTENT "${source}" @ONLY NEWLINE_STYLE UNIX)
	add_pc_link_test(broken_${name} "${copy}")
	add_test(NAME control_${name} COMMAND broken_${name})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL ${case}:")
endfunction()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${LINK_DIR}/pc_link_core.c")

add_source_control(check_table transfers "0x00, 0x07, 0x0E" "0x00, 0x07, 0x0F")
add_source_control(check_unread "changed byte" "byte == core->check" "true")
add_source_control(wrapped length "(size <= (end - address))" "((address + size) <= end)")
add_source_control(past_end address "(size <= (end - address))" "(size <= (end - address + 1))")
add_source_control(own_written address "_overlaps(address, size, &core->own)" "false")
add_source_control(kept_written address "_overlaps(address, size, &core->kept[i])" "false")
add_source_control(partition address "= (partition == 0) || (partition == PARTITION_THROUGH)" "= (partition != 1)")
add_source_control(staging_past "execute refused" "(to - from) > core->staging_size" "false")
add_source_control(unstaged "execute damaged" "core->place = PC_LINK_AT(core->staged_from + (address - core->staged_address))"
	"core->place = PC_LINK_AT(address)")
add_source_control(straddle straddle "piece = core->own.start - address;" "")
add_source_control(lost_ignored "lost byte" "_noise(core, PC_LINK_STATUS_LINE);" "")
add_source_control(quiet_silent cut "reason = PC_LINK_STATUS_LINE;" "")
add_source_control(unknown_in_step "unknown command" "core->counts.refused++;
			_noise(core, PC_LINK_STATUS_OK);" "")
add_source_control(answer_goes_on "cut answer" "// what it sends starts isn't known.
		_noise(core, PC_LINK_STATUS_OK);" "")
add_source_control(layout_unread "asset refused" "_long_get(&core->header[9]) != asset->layout" "false")
add_source_control(size_unread "asset refused" "core->size != asset->size" "false")
add_source_control(cancel_ignored "asset cancelled" "core->reason = status;
		core->state = PC_LINK_STATE_DISCARD;" "")
add_source_control(parts_packed asset "from += whole;" "from += size;")
add_source_control(log_stays log "core->check = __pc_link_check(core->check, *byte);
		core->left--;" "core->left--;")
add_source_control(log_position log "start(core->entry, core->size, &first)" "start(first, core->size, &first)")
add_source_control(guest_unasked debug "core->guest->byte(byte)" "false")
add_source_control(words_by_bytes words "core->words ? PC_LINK_WORD_BYTE(core->place) : *core->place" "*core->place")
add_source_control(rate_far divisor "RATE_ERROR_MAX		282UL" "RATE_ERROR_MAX		1000UL")
