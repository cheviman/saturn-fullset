# Name:         CMakeLists.txt
# Description:  sdk/tests/bss_overflow.py's project (#501): programs whose .bss, or cache-through partition, fits in
#               high work RAM or runs past its end, linked with janus.x and with janus.x as it was before #501 (the
#               control). The script builds each one's target alone, since two of them must not link.
# Version:      0.2.0
# Created:      07-12-2026
# Modified:     07-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/tls is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/bss_overflow -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(bss_overflow LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The arrays' sizes. High work RAM is 1 MB and the program starts 16 KB into it (janus.x): 512 KB leaves the rest
# of Janus's program room, and 1 MB can't fit whatever the rest is.
set(BSS_OVERFLOW_FITS 0x80000)
set(BSS_OVERFLOW_PAST 0x100000)

# A program has no IP.BIN here, so the four stack symbols one would give are passed (saturn.cmake's
# saturn_add_program; the values are saturn_add_disc's defaults, as tests/program_specs.py's).
set(_stacks "-Wl,--defsym=___master_stack=0x06004000" "-Wl,--defsym=___slave_stack=0x06001E00"
	"-Wl,--defsym=___master_stack_end=0x06001E00" "-Wl,--defsym=___slave_stack_end=0x06000E00")

# The control's script: janus.x with #501's check taken back, no ASSERT on ___end. It must be there once, or the
# control would not be the old rule.
set(_janus_x "${SATURN_SDK}/janus/libjanus/common/ldscripts/janus.x")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_janus_x}")
file(READ "${_janus_x}" _script)
function(_bss_overflow_rule new_rule old_rule)
	string(FIND "${_script}" "${new_rule}" _first)
	string(FIND "${_script}" "${new_rule}" _last REVERSE)
	if(_first EQUAL -1 OR NOT _first EQUAL _last)
		message(FATAL_ERROR "${_janus_x}: '${new_rule}' must be there once")
	endif()
	string(REPLACE "${new_rule}" "${old_rule}" _script "${_script}")
	set(_script "${_script}" PARENT_SCOPE)
endfunction()
_bss_overflow_rule("ASSERT (___end <=" "ASSERT (1 || ___end <=")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/before_501.x" "${_script}")

# fits: must link. past: .bss past the end, which janus.x's ASSERT must stop. uncached: the cache-through
# partition past the end, which the ASSERT must stop. past_before_501 and uncached_before_501: the same two with the
# control's script, which must link, their arrays past the end.
foreach(_case IN ITEMS "fits|${BSS_OVERFLOW_FITS}|0|" "past|${BSS_OVERFLOW_PAST}|0|"
		"uncached|${BSS_OVERFLOW_PAST}|1|" "past_before_501|${BSS_OVERFLOW_PAST}|0|before_501.x"
		"uncached_before_501|${BSS_OVERFLOW_PAST}|1|before_501.x")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _size)
	list(GET _case 2 _uncached)
	list(GET _case 3 _ld)
	set(_args SOURCES main.c CRASH_SYMBOLS OFF)
	if(_ld)
		list(APPEND _args LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/${_ld}")
	endif()
	saturn_add_program(bss_overflow_${_name} ${_args})
	target_compile_definitions(bss_overflow_${_name} PRIVATE BSS_OVERFLOW_SIZE=${_size})
	if(_uncached)
		target_compile_definitions(bss_overflow_${_name} PRIVATE BSS_OVERFLOW_UNCACHED)
	endif()
	target_link_options(bss_overflow_${_name} PRIVATE ${_stacks})
endforeach()
