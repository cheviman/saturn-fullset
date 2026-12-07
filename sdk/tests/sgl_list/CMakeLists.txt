# Name:         CMakeLists.txt
# Description:  libsgl's VDP1 list test (#18, #271): a disc for each program sgl_list.py writes from
#               spec/sgl/records/list_*.txt (SGL_LIST_CASES, a folder with a cases_<name>.c for each of them, and
#               programs.cmake, which names them with their work area's sizes).
# Version:      0.3.0
# Created:      30-11-2026
# Modified:     06-12-2026 (0.2.0: polygon.c comes in libsgl.a, #386)
#               07-12-2026 (0.3.0: the late frame's disc and its two controls, #510)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_list LANGUAGES C ASM)

if(NOT SATURN_SDK OR NOT SGL_LIST_CASES)
	message(FATAL_ERROR "SATURN_SDK (the repository's sdk/ folder) and SGL_LIST_CASES are needed")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# SGL_LIST_PROGRAMS: "name:MaxPolygons:MaxVertices:SortListSize:SpriteBufSize" each
include("${SGL_LIST_CASES}/programs.cmake")

set(_libsgl "${SATURN_SDK}/janus/libsgl")
foreach(_program IN LISTS SGL_LIST_PROGRAMS)
	string(REPLACE ":" ";" _fields "${_program}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _polygons)
	list(GET _fields 2 _vertices)
	list(GET _fields 3 _sort_list)
	list(GET _fields 4 _sprite_buf)
	saturn_add_disc(sgl_list_${_name}
		SOURCES replay.c work.c "${SGL_LIST_CASES}/cases_${_name}.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL LIST"
	)
	target_include_directories(sgl_list_${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_libsgl}")
	target_compile_definitions(sgl_list_${_name} PRIVATE
		WORK_MAX_POLYGONS=${_polygons}
		WORK_MAX_VERTICES=${_vertices}
		WORK_SORT_LIST_SIZE=${_sort_list}
		WORK_SPRITE_BUF_SIZE=${_sprite_buf}
	)
endforeach()

# The late frame (#510, late.c): spec/sgl/system.md's run of "A slSynch that returns at once", with the work area at
# the usual sizes. Its two controls link a copy of system.c changed where slSynch returns at once, made at configure
# time as sgl_events' controls are (a system.c without the text stops the configure): sgl_list_late_sent sends the
# list there, for the next V-blank-out (the 01-12 review's reading of libsgl: a list waiting for a V-blank replaced
# by the next one's), and sgl_list_late_now sends it and copies it to VDP1 VRAM at once. Both must fail.
set(_late_work WORK_MAX_POLYGONS=1700 WORK_MAX_VERTICES=2500 WORK_SORT_LIST_SIZE=20472 WORK_SPRITE_BUF_SIZE=122832)
set(_system_source "${_libsgl}/system.c")
set(_system_at_once "\t\tSynchCount = (int8_t)(c + k);\n\t\treturn;")
file(READ "${_system_source}" _system)
string(FIND "${_system}" "${_system_at_once}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "sgl_list_late's controls: ${_system_source} has no slSynch return at once to change")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_system_source}")
set(_late_sent "\t\tSynchCount = (int8_t)(c + k);\n\t\t_sgl_list_send(); /* sgl_list_late_sent */\n\t\treturn;")
set(_late_now
	"\t\tSynchCount = (int8_t)(c + k);\n\t\t_sgl_list_send(); _sgl_list_upload(); /* sgl_list_late_now */\n\t\treturn;")
saturn_add_disc(sgl_list_late
	SOURCES late.c work.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL LIST"
)
target_include_directories(sgl_list_late PRIVATE "${_libsgl}")
target_compile_definitions(sgl_list_late PRIVATE ${_late_work})
foreach(_name IN ITEMS sent now)
	string(REPLACE "${_system_at_once}" "${_late_${_name}}" _changed "${_system}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/system_late_${_name}.c" CONTENT "${_changed}" @ONLY
		NEWLINE_STYLE UNIX)
	saturn_add_disc(sgl_list_late_${_name}
		SOURCES late.c work.c "${CMAKE_CURRENT_BINARY_DIR}/system_late_${_name}.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL LIST"
	)
	target_include_directories(sgl_list_late_${_name} PRIVATE "${_libsgl}")
	target_compile_definitions(sgl_list_late_${_name} PRIVATE ${_late_work})
endforeach()
