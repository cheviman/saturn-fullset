# Name:         CMakeLists.txt
# Description:  state_pack_test: libbcl's packers, the state packer and the LZ4 compressor, built for the PC (#1259).
# Version:      0.1.0
# Created:      30-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/state_pack -B build/state_pack
#   cmake --build build/state_pack --config Release
#   ctest --test-dir build/state_pack -C Release --output-on-failure
#
# With the Saturn's toolchain it is the disc of the SH-2's side (main.c), which sdk/tests/state_pack.py configures, runs and
# holds to what state_pack_test gives.

cmake_minimum_required(VERSION 3.21)
project(state_pack_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(LIBBCL "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libbcl")

if(CMAKE_CROSSCOMPILING)
	enable_language(CXX ASM)
	# An installed Janus (state_pack.py --install) comes without this tree's libbcl: its two files are built in the program.
	if(STATE_PACK_INSTALL)
		find_package(Janus 0.1 REQUIRED)
		set(_sources "${LIBBCL}/state_pack.c" "${LIBBCL}/bcl_lz4_pack.c" "${LIBBCL}/bcl_lz4.c")
	else()
		if(NOT SATURN_SDK)
			message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
		endif()
		add_subdirectory("${SATURN_SDK}" sdk)
		set(_sources "")
		set(_libraries LIBRARIES bcl)
	endif()
	saturn_add_disc(state_pack
		SOURCES main.c ${_sources}
		${_libraries}
		IP_TITLE "SATURN-FULLSET STATE PACK"
	)
	target_include_directories(state_pack PRIVATE "${LIBBCL}" "${CMAKE_CURRENT_SOURCE_DIR}")
	return()
endif()

set(CMAKE_C_EXTENSIONS OFF)

add_executable(state_pack_test state_pack_test.c "${LIBBCL}/bcl_lz4_pack.c" "${LIBBCL}/bcl_lz4.c" "${LIBBCL}/lz4/lz4.c")
target_include_directories(state_pack_test PRIVATE "${LIBBCL}")
if(MSVC)
	target_compile_options(state_pack_test PRIVATE /W3 /WX /utf-8)
	target_compile_definitions(state_pack_test PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_options(state_pack_test PRIVATE -Wall -Wextra -Werror)
endif()

enable_testing()
add_test(NAME state_pack_test COMMAND state_pack_test)
# The control: one byte of what was unpacked must fail it.
add_test(NAME state_pack_test_control COMMAND state_pack_test --control)
set_tests_properties(state_pack_test_control PROPERTIES WILL_FAIL TRUE)
