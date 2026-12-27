# Name:         CMakeLists.txt
# Description:  wheel_force_test (#1071): Janus's smpc_wheel_force.c built for the PC and run against a model of the wheel
#               adapter written from docs/wheel-force.md, and the controls: the test with its line spoilt, and with copies of
#               the library that break one rule each. All of them must fail, each in the case that is about it.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/wheel_force -B build/wheel_force
#   cmake --build build/wheel_force --config Release
#   ctest --test-dir build/wheel_force -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(wheel_force_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus")
set(SMPC_DIR "${LIBJANUS}/scu/bus/cpu/smpc")
set(DOCUMENT "${CMAKE_CURRENT_SOURCE_DIR}/../../../docs/wheel-force.md")

function(add_wheel_force_test name library)
	add_executable(${name} wheel_force_test.c adapter.c "${library}")
	# smpc_test's stand-ins for the SH-2's and the SCU's headers (../smpc, ../mm)
	target_include_directories(${name} PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/../smpc/host"
		"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
		"${SMPC_DIR}"
		"${LIBJANUS}/kernel"
		"${LIBJANUS}/gamemath")
	if(MSVC)
		target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
		# smpc/smc.h uses a builtin of GCC, in a call the test never makes
		target_compile_options(${name} PRIVATE /W4 /WX /utf-8 /D__builtin_unreachable=__debugbreak)
	else()
		target_compile_options(${name} PRIVATE -Wall -Wextra -Werror -U_FORTIFY_SOURCE)
	endif()
endfunction()

enable_testing()

add_wheel_force_test(wheel_force_test "${SMPC_DIR}/smpc_wheel_force.c")
add_test(NAME wheel_force_test COMMAND wheel_force_test "${DOCUMENT}")

# A control: it passes when the run says that this case failed.
function(add_control name program case)
	add_test(NAME control_${name} COMMAND ${program} "${DOCUMENT}" ${ARGN})
	set_tests_properties(control_${name} PROPERTIES PASS_REGULAR_EXPRESSION "FAIL ${case}:")
endfunction()

# The line spoilt in every message
add_control(line_bit wheel_force_test document --break bit)
add_control(line_time wheel_force_test document --break time)
add_control(line_timeout wheel_force_test message --break timeout)

# The library with one rule broken: name, case that must fail, text, what takes its place
function(add_source_control name case from to)
	file(READ "${SMPC_DIR}/smpc_wheel_force.c" source)
	string(FIND "${source}" "${from}" place)
	if(place EQUAL -1)
		message(FATAL_ERROR "control ${name}: smpc_wheel_force.c doesn't have \"${from}\"")
	endif()
	string(REPLACE "${from}" "${to}" source "${source}")
	set(copy "${CMAKE_CURRENT_BINARY_DIR}/${name}/smpc_wheel_force.c")
	file(CONFIGURE OUTPUT "${copy}" CONTENT "${source}" @ONLY NEWLINE_STYLE UNIX)
	add_wheel_force_test(broken_${name} "${copy}")
	add_control(${name} broken_${name} "${case}")
endfunction()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SMPC_DIR}/smpc_wheel_force.c")

add_source_control(crc_start document "CRC_START		0xFF" "CRC_START		0x00")
add_source_control(hold message "HOLD_US			4U" "HOLD_US			0U")
add_source_control(any_id others "ids[port_idx] != ID_RACING" "ids[port_idx] == ID_UNCONNECTED")
add_source_control(idle_unread "a wheel with its lines at 1" "(LINE_TL | LINES_NIBBLE)) != (LINE_TL | ANSWER_IDLE)" "LINE_TL) != LINE_TL")
add_source_control(resend_late forces "RESEND_FIELDS		4" "RESEND_FIELDS		20")
add_source_control(hang_unseen hang "ALIVE_FIELDS		15" "ALIVE_FIELDS		250")
add_source_control(answer_short message "ANSWER_US		100U" "ANSWER_US		5U")
add_source_control(answer_long late "ANSWER_US		100U" "ANSWER_US		900U")
add_source_control(wrong_kept faults "|| (sent == MESSAGE_WRONG)" "")
add_source_control(shake_kept "not ready" "force->ready = (sent != MESSAGE_NOT_READY);
	if (!force->ready) {" "force->ready = (sent != MESSAGE_NOT_READY);
	if (0) {")
add_source_control(port_kept message "smpc_port_direct_set(port, false);" "")
