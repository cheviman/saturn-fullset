# Name:         CMakeLists.txt
# Description:  The performance meter's test project (#29): the discs that leave what the meter says of known loads
#               (times.c) and that show and hide it over a program's own plane, sprites and colours (screen.c).
#               sdk/tests/perf_meter.py configures it, runs the discs and compares them with the emulator's cycles
#               and dumps.
# Version:      0.1.6
# Created:      30-11-2026
# Modified:     26-12-2026 (0.1.6: the control of the VDP1's time, #1069),
#               26-12-2026 (0.1.5: the change held for the commit, #1068),
#               24-12-2026 (0.1.4: the walks of a page and their control, #605),
#               08-12-2026 (#29: the console disc carries its crash symbols; its wait-off control)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/perf_meter -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(perf_meter LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# A disc: its name, its sources and, after DEFINES, its program's definitions. SYMBOLS: the crash screen gives
# functions and lines, for a disc that runs on a console, where that screen is all there is to read (#29: the first
# console run stopped on an assert whose screen said "this program has no symbols").
function(_disc name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "SOUND;SYMBOLS" "" "SOURCES;DEFINES")
	set(_symbols "")
	if(arg_SYMBOLS)
		set(_symbols CRASH_SYMBOLS ON)
	endif()
	saturn_add_disc(${name}
		SOURCES ${arg_SOURCES}
		LIBRARIES meter layer2d
		IP_TITLE "SATURN-FULLSET PERF METER"
		${_symbols}
	)
	target_compile_definitions(${name} PRIVATE ${arg_DEFINES})
	# times.c fills sound RAM after the driver (#388).
	if(arg_SOUND)
		saturn_add_sound_driver(${name})
	endif()
endfunction()

# The figures, with frt_perf's loops, whose cycles are the SH7604 manual's. perf_meter_times_console is the one for a
# console: the steps go round with the meter shown, and START hides it.
set(_times times.c "${SATURN_SDK}/tests/frt_perf/loops.sx")
_disc(perf_meter_times SOUND SOURCES ${_times})
# The same with the VDP1's change held for the VDP2's commit, for the VDP1's time (#1068).
_disc(perf_meter_times_commit SOUND SOURCES ${_times} DEFINES TEST_CHANGE_COMMIT=1)
_disc(perf_meter_times_console SOUND SYMBOLS SOURCES ${_times} DEFINES TEST_CONSOLE=1)
# And with each memory row walking every heap, as before #605: the meter's self time beside perf_meter_times_console's.
_disc(perf_meter_times_console_walks SOUND SYMBOLS SOURCES ${_times} meter_walks_all.c DEFINES TEST_CONSOLE=1)
# Its control on a console with a SAROO (#29): the same disc with CS0's external wait off, as before #29.
_disc(perf_meter_times_console_wait_off SOUND SYMBOLS SOURCES ${_times} DEFINES TEST_CONSOLE=1 TEST_CART_WAIT_OFF=1)

# Their controls: the program doesn't take the new figures, it adds some thousand cycles to the VDP1's time (#1069), and
# the library (its source built in, so ld takes none of libmeter's) counts with FRC alone.
_disc(perf_meter_times_stale SOUND SOURCES ${_times} DEFINES TEST_CONTROL_STALE=1)
_disc(perf_meter_times_vdp1_off SOUND SOURCES ${_times} DEFINES TEST_CONTROL_VDP1=1)
_disc(perf_meter_times_wrong_counter SOUND SOURCES ${_times} meter_wrong_count.c)

# The heaps one page of the meter walks (#605), counted in a copy of tlsf.c; the control's library walks every heap for
# each memory row.
_disc(perf_meter_walks SOURCES walks.c tlsf_count.c)
_disc(perf_meter_walks_all SOURCES walks.c tlsf_count.c meter_walks_all.c)

# Showing and hiding it, in colour RAM's modes 1 and 0. The _without ones are the same programs with no meter, and
# perf_meter_screen_colours is the control whose library doesn't give the program its colours back.
_disc(perf_meter_screen SOURCES screen.c)
_disc(perf_meter_screen_without SOURCES screen.c DEFINES TEST_WITHOUT=1)
_disc(perf_meter_screen_mode0 SOURCES screen.c DEFINES TEST_CRAM_MODE=0)
_disc(perf_meter_screen_mode0_without SOURCES screen.c DEFINES TEST_CRAM_MODE=0 TEST_WITHOUT=1)
_disc(perf_meter_screen_colours SOURCES screen.c meter_colours.c)
