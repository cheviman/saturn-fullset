# Name:         CMakeLists.txt
# Description:  Janus's exception screen on the console (#348): six discs that take s9's address error on purpose
#               and run __exception_assert's steps with a colour mark after each (main.c). Built like sgl_events:
#               configured with SATURN_SDK, the toolchain file and the reference build's host tools, then the
#               <name>_disc targets.
# Version:      0.4.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(exception_screen LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# name:sgl:wait2:flush:sweep — sgl: s9's state (slInitSystem) and libsgl linked; wait2: SCU DMA level 2 waited after
# the flush; flush 0: the control without the flush, whose page never reaches VRAM on any machine; sweep 1: after
# the verdict, libsgl's registers undone one at a time, 3 s each, in a loop (the console's reading of 30-11-2026:
# the cycle patterns of the other banks); sweep 2: those cycle patterns, bank by bank and timing by timing.
set(_variants "sgl:1:0:1:0" "sgl_wait2:1:1:1:0" "sgl_noflush:1:0:0:0" "janus:0:0:1:0" "sgl_sweep:1:0:1:1"
	"sgl_sweep2:1:0:1:2")

foreach(_variant IN LISTS _variants)
	string(REPLACE ":" ";" _fields "${_variant}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _sgl)
	list(GET _fields 2 _wait2)
	list(GET _fields 3 _flush)
	list(GET _fields 4 _sweep)
	if(_sgl)
		set(_libraries LIBRARIES sgl)
	else()
		set(_libraries)
	endif()
	saturn_add_disc(exception_screen_${_name}
		SOURCES main.c
		${_libraries}
		IP_TITLE "SATURN-FULLSET EXC SCREEN"
	)
	target_compile_definitions(exception_screen_${_name} PRIVATE
		PROBE_SGL=${_sgl} PROBE_WAIT2=${_wait2} PROBE_FLUSH=${_flush} PROBE_SWEEP=${_sweep} PROBE_NAME="${_name}")
endforeach()
