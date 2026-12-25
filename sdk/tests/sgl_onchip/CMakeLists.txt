# Name:         CMakeLists.txt
# Description:  The on-chip modules' vector numbers and levels and the FRT's clock under libsgl (#536, #1055): a disc that
#               leaves them, one that writes its own right before slInitSystem, and the control, both with Janus's
#               start's INTC and FRT
# Version:      0.2.0
# Created:      25-12-2026
# Modified:     25-12-2026 (0.2.0: the FRT's clock, #1055)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
# sdk/tests/sgl_onchip.py configures it.

cmake_minimum_required(VERSION 3.21)
project(sgl_onchip LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/sgl_onchip.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The control's start.c: libsgl's with Janus's numbers and levels, as before #536, and its FRT's clock, as before #1055.
set(_source "${SATURN_SDK}/janus/libsgl/start.c")
file(READ "${_source}" _text)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_source}")
foreach(_change IN ITEMS ".intc = SYS_START_INTC_:BIOS:JANUS" ".frt_clock_div = CPU_FRT_CLOCK_DIV_:128:8")
	string(REPLACE ":" ";" _change "${_change}")
	list(GET _change 0 _field)
	list(GET _change 1 _from)
	list(GET _change 2 _to)
	string(FIND "${_text}" "	${_field}${_from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "the control: ${_source} has no '${_field}${_from}' to change")
	endif()
	string(REPLACE "	${_field}${_from}" "	${_field}${_to}" _text "${_text}")
endforeach()
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/start_janus.c" CONTENT "${_text}" @ONLY)

foreach(_control IN ITEMS "" _control)
	foreach(_own IN ITEMS 0 1)
		set(_disc sgl_onchip_${_own}${_control})
		set(_sources main.c)
		if(_control)
			list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/start_janus.c")
		endif()
		saturn_add_disc(${_disc}
			SOURCES ${_sources}
			LIBRARIES sgl
			IP_TITLE "SATURN-FULLSET SGL ONCHIP"
		)
		target_include_directories(${_disc} PRIVATE "${SATURN_SDK}/janus/libsgl")
		target_compile_definitions(${_disc} PRIVATE TEST_OWN=${_own})
	endforeach()
endforeach()
