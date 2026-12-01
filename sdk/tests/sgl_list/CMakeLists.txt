# Name:         CMakeLists.txt
# Description:  libsgl's VDP1 list test (#18, #271): a disc for each program sgl_list.py writes from
#               spec/sgl/records/list_*.txt (SGL_LIST_CASES, a folder with a cases_<name>.c for each of them, and
#               programs.cmake, which names them with their work area's sizes).
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_list LANGUAGES C ASM)

if(NOT SATURN_SDK OR NOT SGL_LIST_CASES)
	message(FATAL_ERROR "SATURN_SDK (the repository's sdk/ folder) and SGL_LIST_CASES are needed")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# SGL_LIST_PROGRAMS: "name:MaxPolygons:MaxVertices:SortListSize:SpriteBufSize" each
include("${SGL_LIST_CASES}/programs.cmake")

# polygon.c isn't in libsgl.a until spec/ gives Single_Plane and Dual_Plane's values: the test builds it with two
# values of its own (SGL_LIST_PLANES, sgl_list.py's).
set(_libsgl "${SATURN_SDK}/janus/libsgl")
foreach(_program IN LISTS SGL_LIST_PROGRAMS)
	string(REPLACE ":" ";" _fields "${_program}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _polygons)
	list(GET _fields 2 _vertices)
	list(GET _fields 3 _sort_list)
	list(GET _fields 4 _sprite_buf)
	saturn_add_disc(sgl_list_${_name}
		SOURCES replay.c work.c "${SGL_LIST_CASES}/cases_${_name}.c" "${_libsgl}/polygon.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL LIST"
	)
	target_include_directories(sgl_list_${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_libsgl}")
	target_compile_definitions(sgl_list_${_name} PRIVATE
		${SGL_LIST_PLANES}
		WORK_MAX_POLYGONS=${_polygons}
		WORK_MAX_VERTICES=${_vertices}
		WORK_SORT_LIST_SIZE=${_sort_list}
		WORK_SPRITE_BUF_SIZE=${_sprite_buf}
	)
endforeach()
