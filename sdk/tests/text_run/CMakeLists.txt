# Name:         CMakeLists.txt
# Description:  The text run test (#929): text_run draws scene.h's strings through text_vdp1_draw and again a sprite at
#               a time, and text_run.py checks the command tables both left against the VDP1 manual. A string's glyphs
#               after the first go through draw_list.c's __draw_list_sprite_again, which writes a table from the one
#               before; each control is the same program over a draw_list.c where that call is wrong: it takes the next
#               character, or it doesn't look at the corner's range.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(text_run
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET TEXT RUN"
)

# As draw_list_windows names it: ninja refuses the same file named in two ways.
get_filename_component(_draw_list "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_draw_list}")

# The control's draw_list.c, made as draw_list_windows' is (its CMakeLists.txt says why each step): its object defines
# every function of draw_list, so the linker takes none from liblayer2d's.
function(text_run_control name rule broken)
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/draw_list_${name}.c")
	file(READ "${_draw_list}" _source)
	string(FIND "${_source}" "${rule}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "text_run: the control's rule \"${rule}\" is not in ${_draw_list}")
	endif()
	string(REPLACE "${rule}" "${broken}" _source "${_source}")
	file(WRITE "${_copy}" "#undef NDEBUG\n${_source}")
	set_source_files_properties("${_copy}" PROPERTIES
		COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_CURRENT_BINARY_DIR}/="
		INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
	string(TOUPPER "${name}" _title)
	saturn_add_disc(text_run_${name}
		SOURCES main.c "${_copy}"
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET TEXT RUN ${_title}"
	)
endfunction()

text_run_control(character
	"_HIGH(character >> 3) | again->size"
	"_HIGH((character >> 3) + (0x60 >> 3)) | again->size")
text_run_control(range
	"((_VERTEX_BITS(corner) & _VERTEX_WRONG) != 0)"
	"false")
