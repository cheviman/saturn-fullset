# Name:         CMakeLists.txt
# Description:  libsgl's VDP1 list test (#18, #271): a disc for each program sgl_list.py writes from
#               spec/sgl/records/list_*.txt (SGL_LIST_CASES, a folder with a cases_<name>.c for each of them, and
#               programs.cmake, which names them with their work area's sizes).
# Version:      0.6.1
# Created:      30-11-2026
# Modified:     29-12-2026 (0.6.1: libjanus/scu for the scu-internal.h of the system.c copied, #1154),
#               06-12-2026 (0.2.0: polygon.c comes in libsgl.a, #386)
#               07-12-2026 (0.3.0: the late frame's disc and its two controls, #510)
#               07-12-2026 (0.4.0: negative.c's discs and three controls, #505)
#               08-12-2026 (0.5.0: the clearing command's controls break the options list.c passes, #579)
#               09-12-2026 (0.5.1: the late controls over slSynch's call of Janus's vdp_frame_wait, #582)
#               25-12-2026 (0.5.2: the cases built for size, #1044)
#               29-12-2026 (0.6.0: sgl_list_late_sent leaves the count to the V-blank-in step from there, #550)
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
	# The records' calls, one after another, built for size: nothing here goes by their time, and sgl_list_depth's went
	# past SGL's system area with the 11 KB libsgl grew in #1044.
	set_source_files_properties("${SGL_LIST_CASES}/cases_${_name}.c" PROPERTIES COMPILE_OPTIONS -Os)
	target_include_directories(sgl_list_${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	target_compile_definitions(sgl_list_${_name} PRIVATE
		WORK_MAX_POLYGONS=${_polygons}
		WORK_MAX_VERTICES=${_vertices}
		WORK_SORT_LIST_SIZE=${_sort_list}
		WORK_SPRITE_BUF_SIZE=${_sprite_buf}
	)
endforeach()

# The late frame (#510, late.c): spec/sgl/system.md's run of "A slSynch that returns at once", with the work area at
# the usual sizes. Its two controls link a copy of system.c changed where slSynch returns at once, made at configure
# time as sgl_events' controls are (a system.c without the text stops the configure): sgl_list_late_sent leaves
# SynchCount to the V-blank-in from there, so that a list goes at the next V-blank-out whatever SynchCount holds,
# and sgl_list_late_now sends the list and copies it to VDP1 VRAM at once. Both must fail.
set(_late_work WORK_MAX_POLYGONS=1700 WORK_MAX_VERTICES=2500 WORK_SORT_LIST_SIZE=20472 WORK_SPRITE_BUF_SIZE=122832)
set(_system_source "${_libsgl}/system.c")
set(_system_at_once "\t(void)vdp_frame_wait(&_sgl_frame);\n")
file(READ "${_system_source}" _system)
string(FIND "${_system}" "${_system_at_once}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "sgl_list_late's controls: ${_system_source} has no slSynch return at once to change")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_system_source}")
set(_late_sent
	"\tif (!vdp_frame_wait(&_sgl_frame)) {\n\t\t_sgl_frame.count_at = VDP_FRAME_COUNT_VBLANK_IN; /* sgl_list_late_sent */\n\t}\n")
set(_late_now
	"\tif (!vdp_frame_wait(&_sgl_frame)) {\n\t\t_sgl_list_send(); _sgl_list_upload(); /* sgl_list_late_now */\n\t}\n")
saturn_add_disc(sgl_list_late
	SOURCES late.c work.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL LIST"
)
target_include_directories(sgl_list_late PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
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
	target_include_directories(sgl_list_late_${_name} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	target_compile_definitions(sgl_list_late_${_name} PRIVATE ${_late_work})
endforeach()

# negative.c (#505): system.md's frames with a negative frame count, one disc for each of sgl_list.py's
# NEGATIVE_RUNS (name:slInitSystem's first argument:its third, in programs.cmake), and three controls run as the
# first, each from a copy of list.c with one rule broken: no clearing command, its size the width and height, and
# the 16th word written 0 (#509).
set(_list_source "${_libsgl}/list.c")
file(READ "${_list_source}" _list)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_list_source}")
foreach(_run IN LISTS SGL_LIST_NEGATIVE)
	string(REPLACE ":" ";" _fields "${_run}")
	list(GET _fields 0 _name)
	list(GET _fields 1 _tv)
	list(GET _fields 2 _frames)
	saturn_add_disc(sgl_list_negative_${_name}
		SOURCES negative.c work.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL LIST"
	)
	target_include_directories(sgl_list_negative_${_name} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	target_compile_definitions(sgl_list_negative_${_name} PRIVATE ${_late_work} TEST_TV=${_tv} TEST_FRAME_COUNT=${_frames})
endforeach()
list(GET SGL_LIST_NEGATIVE 0 _first)
string(REPLACE ":" ";" _fields "${_first}")
list(GET _fields 1 _first_tv)
list(GET _fields 2 _first_frames)
# The clearing command is draw_list_work's option, which list.c passes (#579): none at all, and a screen one dot
# wider, its size then the width (not less 1).
set(_negative_none_old ".clear = (_sgl_system.frames < 0) ? DRAW_LIST_WORK_CLEAR_EACH_FRAME : DRAW_LIST_WORK_CLEAR_NONE,")
set(_negative_none_new ".clear = DRAW_LIST_WORK_CLEAR_NONE, /* sgl_list_negative_none */")
set(_negative_size_old ".clear_width = _sgl_system.width,")
set(_negative_size_new ".clear_width = _sgl_system.width + 1, /* sgl_list_negative_size */")
# The 16th word sent: every table's 16 words, the entry's 16th in VDP1 VRAM's (#579: draw_list_work sends the words
# list.c gives it).
set(_negative_word16_old ".sent_words = SGL_SENT_WORDS,")
set(_negative_word16_new ".sent_words = SGL_CMD_WORDS, /* sgl_list_negative_word16 */")
foreach(_name IN ITEMS none size word16)
	string(FIND "${_list}" "${_negative_${_name}_old}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "sgl_list_negative_${_name}: ${_list_source} has no text to change")
	endif()
	string(REPLACE "${_negative_${_name}_old}" "${_negative_${_name}_new}" _changed "${_list}")
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/list_negative_${_name}.c" CONTENT "${_changed}" @ONLY
		NEWLINE_STYLE UNIX)
	saturn_add_disc(sgl_list_negative_${_name}
		SOURCES negative.c work.c "${CMAKE_CURRENT_BINARY_DIR}/list_negative_${_name}.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL LIST"
	)
	target_include_directories(sgl_list_negative_${_name} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	target_compile_definitions(sgl_list_negative_${_name} PRIVATE ${_late_work} TEST_TV=${_first_tv}
		TEST_FRAME_COUNT=${_first_frames})
endforeach()
