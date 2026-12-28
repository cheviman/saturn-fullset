# Name:         CMakeLists.txt
# Description:  sdk/tests/bss_overflow.py's project (#501, #533): programs whose .bss, or cache-through partition,
#               fits in high work RAM or runs past its end, linked with janus.x and with janus.x as it was before #501
#               (the control); and programs on the SGL face whose .bss fits below SGL's system area or runs into it,
#               with sgl.x and without it (the control). The script builds each one's target alone, since three of
#               them must not link.
#               #552: SGL's system area's start read back from one SGL program, three ways, and the control.
#               #1123: programs with a stack in high work RAM whose .bss ends below it or runs into it.
# Version:      0.5.0
# Created:      07-12-2026
# Modified:     08-12-2026
#               14-12-2026 (0.4.0: sgl_symbols and sgl_layout_control, #552)
#               28-12-2026 (0.5.0: the stacks in high work RAM, #1123)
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

# #533: a program on the SGL face ends below SGL's system area, 060FB800H (spec/sgl/system.md, "The memory map"),
# which libsgl's sgl.x checks. sgl_probe, with a 16-byte array, says where such a program's own sections end; with
# its ___end bss_overflow.py works out the arrays that put the next three in the 18 KB between 060FB800H and
# high work RAM's end, and configures again with them: sgl_fits ends 8 KB below the system area and must link,
# sgl_past 8 KB into it and must not, sgl.x naming it, and plain_past, the same end without libsgl, must link, as
# high work RAM's end is still its limit. sgl_past_before_533 is the control: sgl_past linked with sgl-main.specs as
# it was before #533, without sgl.x, which must link, its ___end in the system area. Its specs are written from
# sgl-main.specs, which must name sgl.x once, or the control would not be the old rule.
set(_sgl_main_specs "${SATURN_SDK}/janus/libsgl/specs/sgl-main.specs")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_sgl_main_specs}")
file(READ "${_sgl_main_specs}" _specs)
string(FIND "${_specs}" " sgl.x%s" _first)
string(FIND "${_specs}" " sgl.x%s" _last REVERSE)
if(_first EQUAL -1 OR NOT _first EQUAL _last)
	message(FATAL_ERROR "${_sgl_main_specs}: ' sgl.x%s' must be there once")
endif()
string(REGEX MATCH "\\*endfile:\n[^\n]*\n" _endfile "${_specs}")
if(NOT _endfile MATCHES " sgl\\.x%s")
	message(FATAL_ERROR "${_sgl_main_specs}: its *endfile doesn't name sgl.x")
endif()
string(REPLACE " sgl.x%s" "" _endfile "${_endfile}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/before_533.specs" "# sgl-main.specs' *endfile before #533\n\n${_endfile}")

set(BSS_OVERFLOW_PROBE 16)
saturn_add_program(bss_overflow_sgl_probe SOURCES main.c LIBRARIES sgl CRASH_SYMBOLS OFF)
target_compile_definitions(bss_overflow_sgl_probe PRIVATE BSS_OVERFLOW_SIZE=${BSS_OVERFLOW_PROBE} BSS_OVERFLOW_SGL_READS)
target_link_options(bss_overflow_sgl_probe PRIVATE ${_stacks})

# #552: 060FB800H is written once, sgl_layout.h's SGL_SYSTEM_START. bss_overflow.py reads it back from sgl_probe three
# ways: sgl.x's symbol (___janus_sgl_system_start, sgl-layout.o's), the heap's end (sys_start's heap_end, libsgl's
# start.o) and TransList (workarea.c). sgl_symbols is the probe with its crash symbols, whose .bin is only made when
# satsym finds saturn.cmake's limit, that symbol, in it. sgl_layout_control is the probe with a start description of
# its own whose heap's end is 2 KB lower, as a hand change to start.c would leave it: the same check must fail there.
# Both read the two objects (BSS_OVERFLOW_SGL_READS, main.c), or LTO leaves neither for nm.
saturn_add_program(bss_overflow_sgl_symbols SOURCES main.c LIBRARIES sgl CRASH_SYMBOLS ON)
target_compile_definitions(bss_overflow_sgl_symbols PRIVATE BSS_OVERFLOW_SIZE=${BSS_OVERFLOW_PROBE})
target_link_options(bss_overflow_sgl_symbols PRIVATE ${_stacks})
saturn_add_program(bss_overflow_sgl_layout_control SOURCES main.c LIBRARIES sgl CRASH_SYMBOLS OFF)
target_compile_definitions(bss_overflow_sgl_layout_control PRIVATE BSS_OVERFLOW_SIZE=${BSS_OVERFLOW_PROBE}
	BSS_OVERFLOW_SGL_READS BSS_OVERFLOW_HEAP_END=0x060FB000)
target_link_options(bss_overflow_sgl_layout_control PRIVATE ${_stacks})
foreach(_case IN ITEMS "sgl_fits|BSS_OVERFLOW_SGL_FITS|sgl|" "sgl_past|BSS_OVERFLOW_SGL_PAST|sgl|"
		"sgl_past_before_533|BSS_OVERFLOW_SGL_PAST|sgl|before_533.specs" "plain_past|BSS_OVERFLOW_PLAIN_PAST||")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _size)
	list(GET _case 2 _libraries)
	list(GET _case 3 _specs_file)
	if(NOT DEFINED ${_size})
		continue()
	endif()
	saturn_add_program(bss_overflow_${_name} SOURCES main.c LIBRARIES ${_libraries} CRASH_SYMBOLS OFF)
	target_compile_definitions(bss_overflow_${_name} PRIVATE BSS_OVERFLOW_SIZE=${${_size}})
	target_link_options(bss_overflow_${_name} PRIVATE ${_stacks})
	# After saturn.cmake's specs on the link line, so its *endfile replaces sgl-main.specs'.
	if(_specs_file)
		target_link_options(bss_overflow_${_name} PRIVATE "-specs=${CMAKE_CURRENT_BINARY_DIR}/${_specs_file}")
	endif()
endforeach()

# #1123: a stack in high work RAM above the program is above its .bss too. Its top is high work RAM's end and it holds
# 40 KB (BSS_OVERFLOW_HIGH_STACK_SIZE), so it ends at 060F6000H; the other CPU keeps its default. bss_overflow.py works
# out from the fits program's ___end the arrays that end just below that stack's end and just past it, and configures
# again with them: for each CPU, stack_<cpu>_fits must link, stack_<cpu>_past must not, janus.x naming that stack, and
# stack_<cpu>_past_before_1123, the control, must link with janus.x without #1123's check.
set(BSS_OVERFLOW_HIGH_STACK_TOP 0x06100000)
set(BSS_OVERFLOW_HIGH_STACK_SIZE 0xA000)
math(EXPR _high_end "${BSS_OVERFLOW_HIGH_STACK_TOP} - ${BSS_OVERFLOW_HIGH_STACK_SIZE}" OUTPUT_FORMAT HEXADECIMAL)
file(READ "${_janus_x}" _script)
foreach(_cpu IN ITEMS master slave)
	_bss_overflow_rule("ASSERT ((___${_cpu}_stack_end & ~0xE0000000) >= ___end"
		"ASSERT (1 || (___${_cpu}_stack_end & ~0xE0000000) >= ___end")
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/before_1123.x" "${_script}")
set(_master_high "-Wl,--defsym=___master_stack=${BSS_OVERFLOW_HIGH_STACK_TOP}"
	"-Wl,--defsym=___master_stack_end=${_high_end}" "-Wl,--defsym=___slave_stack=0x06001E00"
	"-Wl,--defsym=___slave_stack_end=0x06000E00")
set(_slave_high "-Wl,--defsym=___master_stack=0x06004000" "-Wl,--defsym=___master_stack_end=0x06001E00"
	"-Wl,--defsym=___slave_stack=${BSS_OVERFLOW_HIGH_STACK_TOP}" "-Wl,--defsym=___slave_stack_end=${_high_end}")
foreach(_cpu IN ITEMS master slave)
	foreach(_case IN ITEMS "fits|BSS_OVERFLOW_STACK_FITS|" "past|BSS_OVERFLOW_STACK_PAST|"
			"past_before_1123|BSS_OVERFLOW_STACK_PAST|before_1123.x")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _name)
		list(GET _case 1 _size)
		list(GET _case 2 _ld)
		if(NOT DEFINED ${_size})
			continue()
		endif()
		set(_args SOURCES main.c CRASH_SYMBOLS OFF)
		if(_ld)
			list(APPEND _args LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/${_ld}")
		endif()
		saturn_add_program(bss_overflow_stack_${_cpu}_${_name} ${_args})
		target_compile_definitions(bss_overflow_stack_${_cpu}_${_name} PRIVATE BSS_OVERFLOW_SIZE=${${_size}})
		target_link_options(bss_overflow_stack_${_cpu}_${_name} PRIVATE ${_${_cpu}_high})
	endforeach()
endforeach()
