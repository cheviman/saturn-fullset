# Name:         CMakeLists.txt
# Description:  The C library test's project (#48, step 5): cJSON's own Unity suite, its sources as the submodule
#               cJSON/ pins them (v1.7.19) and unchanged, one disc per test program as cJSON's tests/CMakeLists.txt
#               makes one executable per test, and the control, parse_number with every number strtod reads one
#               more. sdk/tests/cjson.py configures it, runs every disc with --sci-out and reads Unity's report.
# Version:      0.1.0
# Created:      24-11-2026
# Modified:     24-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cjson -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF

cmake_minimum_required(VERSION 3.21)
project(cjson_suite LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(CJSON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cJSON")
if(NOT EXISTS "${CJSON_DIR}/tests/unity/src/unity.c")
	message(FATAL_ERROR "cJSON/ is empty: git submodule update --init sdk/tests/cjson/cJSON")
endif()

# cJSON's tests/CMakeLists.txt's unity_tests, in its order, less parse_examples, and two of its three
# cjson_utils_tests, less json_patch_tests: both read their inputs with fopen (tests/common.h's read_file), and
# Janus has no file to open yet: satdisc writes ISO 9660 Level 1 (8.3) names, not inputs/test1.expected or
# json-patch-tests/*.json, and picolibc's fopen needs open, read, lseek and close, which libjanus doesn't give
# (#195).
set(CJSON_TESTS
	parse_number
	parse_hex4
	parse_string
	parse_array
	parse_object
	parse_value
	print_string
	print_number
	print_array
	print_object
	print_value
	misc_tests
	parse_with_opts
	compare_tests
	cjson_add
	readme_examples
	minify_tests
)
set(CJSON_UTILS_TESTS
	old_utils_tests
	misc_utils_tests
)

# Each test includes ../cJSON.c (tests/common.h), so cJSON itself is in the test's own source, as on the host,
# where the cjson library it also links adds nothing. The definitions are those cJSON's CMakeLists.txt gives
# every source by default (ENABLE_PUBLIC_SYMBOLS and ENABLE_LOCALES on): with ENABLE_LOCALES cJSON asks
# localeconv for the decimal point. Everything else is Janus's own flags, as for any program: cJSON's
# CMakeLists.txt adds only warnings, -std=c89 and -fstack-protector-strong, and its tests/CMakeLists.txt only
# takes some of them back for Unity.
set(CJSON_DEFINITIONS CJSON_API_VISIBILITY CJSON_EXPORT_SYMBOLS ENABLE_LOCALES)

#? The master's stack is the top of low work RAM (map.h's LWRAM(LWRAM_SIZE), 1 MB that libjanus doesn't use),
#  not the default 0x06004000: that one ends at the slave's stack, 0x06001E00, 8.5 KB, and misc_tests nests
#  parse_value 1,000 deep (CJSON_NESTING_LIMIT, 40 bytes a level) and cJSON_Duplicate_rec 10,000 deep
#  (CJSON_CIRCULAR_LIMIT, 28 bytes a level). On the default stack misc_tests wrote over the slave's stack and the
#  BIOS's vectors at 0x06000000 (VBR) and never printed again (24-11-2026). Until #194 decides the stacks.
set(CJSON_MASTER_STACK 0x00300000)

function(cjson_test_disc disc test)
	set(_sources "${CJSON_DIR}/tests/${test}.c" "${CJSON_DIR}/tests/unity/src/unity.c" ${ARGN})
	saturn_add_disc(${disc}
		SOURCES ${_sources}
		IP_TITLE "SATURN-FULLSET CJSON"
		IP_MASTER_STACK_ADDR ${CJSON_MASTER_STACK}
	)
	target_compile_definitions(${disc} PRIVATE ${CJSON_DEFINITIONS})
endfunction()

foreach(_test IN LISTS CJSON_TESTS)
	cjson_test_disc(cjson_${_test} ${_test})
endforeach()
foreach(_test IN LISTS CJSON_UTILS_TESTS)
	cjson_test_disc(cjson_${_test} ${_test} "${CJSON_DIR}/cJSON_Utils.c")
endforeach()

# The control: parse_number with strtod wrapped, so each number cJSON parses comes back one more
# (control_strtod.c). cjson.py expects the failures the same control gives on the host.
cjson_test_disc(cjson_control parse_number "${CMAKE_CURRENT_SOURCE_DIR}/control_strtod.c")
target_link_options(cjson_control PRIVATE "-Wl,--wrap=strtod")
