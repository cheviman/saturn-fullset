# Name:         CMakeLists.txt
# Description:  render_list_call() with the interrupts masked (#1209): main.c, and two controls that link a copy of
#               libmic3d's render.c with one of the call's looks changed: mic3d_call_mask_busy asks vdp1_sync_busy(),
#               which unmasks, as before #1209, and mic3d_call_mask_noput doesn't look at a put's transfer, which the
#               call then waits for with the interrupt shut out. mic3d_call_mask.py runs and checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(mic3d_call_mask
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D CALL MASK"
)

# No CMAKE_CONFIGURE_DEPENDS on render.c, as in tests/mic3d: samples/demo3d names it, and ninja refuses two directories naming
# the same file.
get_filename_component(_render_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/render.c" ABSOLUTE)
set(_look "__vdp1_sync_pending() || __vdp1_sync_put_pending()")
file(READ "${_render_source}" _render)
string(FIND "${_render}" "${_look}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_call_mask: ${_render_source} has no '${_look}' to change")
endif()

foreach(_control IN ITEMS busy noput)
	if(_control STREQUAL "busy")
		string(REPLACE "${_look}" "vdp1_sync_busy() || __vdp1_sync_put_pending()" _copy "${_render}")
	else()
		string(REPLACE "${_look}" "__vdp1_sync_pending()" _copy "${_render}")
	endif()
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file)
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/render_${_control}.c" CONTENT "${_copy}" @ONLY
		NEWLINE_STYLE UNIX)
	saturn_add_disc(mic3d_call_mask_${_control}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/render_${_control}.c"
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D CALL MASK"
	)
	# render.c's own headers, libmic3d's internal ones
	target_include_directories(mic3d_call_mask_${_control} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
endforeach()
