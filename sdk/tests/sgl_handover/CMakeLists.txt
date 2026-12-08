# Name:         CMakeLists.txt
# Description:  libsgl's hand-over of the VDP2 registers (#571): one disc for each run main.c makes, system.md's
#               v_f1, v_f2, v_exten, v_ramctl and v_direct, the scroll run and the tv run (#250's steps, from the
#               tv_steps.h sgl_handover.py writes); sgl_handover.py builds this project, dumps each disc at frame
#               1200 and reads the frames' VDP2 writes in the native's --events. SGL_HANDOVER_CONTROL builds them as
#               one of its controls.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_handover LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(SGL_HANDOVER_STEPS_DIR "" CACHE PATH "the folder of sgl_handover.py's tv_steps.h")
if(NOT SGL_HANDOVER_STEPS_DIR)
	message(FATAL_ERROR "SGL_HANDOVER_STEPS_DIR is not set: sgl_handover.py writes tv_steps.h there")
endif()

# The controls, each of which sgl_handover.py must fail, link a copy of libsgl's system.c changed at configure time,
# as sgl_system's intf controls do (a system.c without the text stops the configure):
# - lost: the V-blank-in hands the shadow to Janus's vdp2_sync from its callback, libsgl's way before #571, a request
#   Janus's handler loses: nothing reaches VDP2;
# - quiet: slTVOff writes the shadow alone, no TVMD write during the call (system.md, #250);
# - clear: slTVOff is Janus's vdp2_tvmd_display_clear, which clears BDCLMD with DISP (TVMD 0000, where system.md
#   gives 0100), and writes no TVMD during the call either.
set(SGL_HANDOVER_CONTROL "" CACHE STRING "a control: lost, quiet, clear, or nothing")
set(_system "")
if(SGL_HANDOVER_CONTROL)
	set(_lost_from "\t\t_sgl_vdp2_send();\n\t\t_sgl_system.commit_due = false;")
	set(_lost_to "\t\tvdp2_sync(); /* lost */\n\t\t_sgl_system.commit_due = false;")
	set(_quiet_from "\t*tvmd &= (uint16_t)~TVMD_DISP;\n\t_sgl_bus_write16((uint32_t)VDP2(TVMD), *tvmd);")
	set(_quiet_to "\t*tvmd &= (uint16_t)~TVMD_DISP; /* quiet */")
	set(_clear_from "\tuint16_t * const tvmd = _sgl_vdp2_reg(TVMD);\n\n\t*tvmd &= (uint16_t)~TVMD_DISP;\n\t_sgl_bus_write16((uint32_t)VDP2(TVMD), *tvmd);")
	set(_clear_to "\tvdp2_tvmd_display_clear(); /* clear */")
	if(NOT DEFINED _${SGL_HANDOVER_CONTROL}_from)
		message(FATAL_ERROR "SGL_HANDOVER_CONTROL: lost, quiet, clear or nothing, not '${SGL_HANDOVER_CONTROL}'")
	endif()
	set(_libsgl "${SATURN_SDK}/janus/libsgl")
	file(READ "${_libsgl}/system.c" _source)
	string(FIND "${_source}" "${_${SGL_HANDOVER_CONTROL}_from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "${SGL_HANDOVER_CONTROL}: ${_libsgl}/system.c has no text to change")
	endif()
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libsgl}/system.c")
	string(REPLACE "${_${SGL_HANDOVER_CONTROL}_from}" "${_${SGL_HANDOVER_CONTROL}_to}" _changed "${_source}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	set(_system "${CMAKE_CURRENT_BINARY_DIR}/system_${SGL_HANDOVER_CONTROL}.c")
	file(CONFIGURE OUTPUT "${_system}" CONTENT "${_changed}" @ONLY NEWLINE_STYLE UNIX)
endif()

foreach(_run IN ITEMS "f1:1" "f2:2" "exten:3" "ramctl:4" "direct:5" "scroll:6" "tv:7")
	string(REPLACE ":" ";" _pair "${_run}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _number)
	saturn_add_disc(sgl_handover_${_name}
		SOURCES main.c ${_system}
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL HANDOVER"
	)
	target_compile_definitions(sgl_handover_${_name} PRIVATE HANDOVER_RUN=${_number})
	target_include_directories(sgl_handover_${_name} PRIVATE "${SGL_HANDOVER_STEPS_DIR}")
	if(_system)
		target_include_directories(sgl_handover_${_name} PRIVATE "${SATURN_SDK}/janus/libsgl")
	endif()
endforeach()
