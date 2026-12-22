# Name:         CMakeLists.txt
# Description:  The draw_list windows test (#572): draw_list_windows draws scene.h's two windows through liblayer2d's
#               draw_list in DRAW_LIST_MODE_REFUSE, and draw_list_windows.py checks its command tables, the calls'
#               results and its frame against the VDP1 manual. The control is the same program over a draw_list.c
#               whose second window writes no user clip: the table that held it becomes a second local coordinate
#               set, so the second window's sprites are clipped by the first window's clip, and the script must
#               fail on table 6 and on the frame.
#               draw_list_windows_ndebug is the program over a draw_list.c without its asserts, with a control of its
#               own (#929).
# Version:      0.1.2
# Created:      08-12-2026
# Modified:     21-12-2026 (0.1.2: the discs without asserts; draw_list.c named without "..", #929),
#               09-12-2026 (0.1.1: the control's copy keeps no build-tree path, its A.BIN the same on every platform)
# Author:       Sebastian Toyos

saturn_add_disc(draw_list_windows
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST WINDOWS"
)

# draw_list.c with something changed, for a disc of its own: its object defines every draw_list function, so the linker
# takes none from liblayer2d's draw_list.o. A rule to break must be found as written, or the control would test nothing.
# Without its "..": ninja refuses the same file named by two tests in two ways (tests/text_run, #929).
get_filename_component(_draw_list "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_draw_list}")
function(draw_list_windows_copy name title head rule broken)
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/draw_list_${name}.c")
	file(READ "${_draw_list}" _source)
	if(NOT rule STREQUAL "")
		string(FIND "${_source}" "${rule}" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "draw_list_windows: the control's rule \"${rule}\" is not in ${_draw_list}")
		endif()
		string(REPLACE "${rule}" "${broken}" _source "${_source}")
	endif()
	file(WRITE "${_copy}" "${head}\n${_source}")
	# The copy is in the build tree, which libjanus.cmake's -fmacro-prefix-map (#103) doesn't take off, so its asserts
	# kept the build tree's absolute path: the control's A.BIN was 90588 bytes built under D:/vs-cheviman/... and 90556
	# under /home/... (round s484's joint run, the one program of 614 whose hash differed). Taken off here too, __FILE__
	# is draw_list_control.c on every platform and in every checkout. //ok, 09-12-2026
	# Its own folder is where draw_list-internal.h is, which isn't installed.
	set_source_files_properties("${_copy}" PROPERTIES
		COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_CURRENT_BINARY_DIR}/="
		INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
	saturn_add_disc(draw_list_windows_${name}
		SOURCES main.c "${_copy}"
		LIBRARIES layer2d
		IP_TITLE "${title}"
	)
endfunction()

# A program is compiled with NDEBUG unless it defines DEBUG (saturn.cmake), and liblayer2d with its asserts on
# (libjanus.cmake): the control's copy undefines it, so its asserts are the library's.
draw_list_windows_copy(control "SATURN-FULLSET DRAW LIST WINDOWS CONTROL" "#undef NDEBUG"
	"_window_clip_write(&_list.tables[_list.count], window);"
	"_window_local_write(&_list.tables[_list.count], window);")

# And the library as LIBJANUS_DEBUG_RELEASE 0 builds it, which must refuse and count the same (#929); its control leaves
# out the check of a sprite the add's short path didn't take.
set(_ndebug "#undef NDEBUG\n#define NDEBUG")
draw_list_windows_copy(ndebug "SATURN-FULLSET DRAW LIST WINDOWS NDEBUG" "${_ndebug}" "" "")
draw_list_windows_copy(ndebug_control "SATURN-FULLSET DRAW LIST WINDOWS NDEBUG CTRL" "${_ndebug}"
	"const bool passed = _sprite_check(sprite, depth);"
	"const bool passed = false; (void)&_sprite_check;")
