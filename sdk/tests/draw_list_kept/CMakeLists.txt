# Name:         CMakeLists.txt
# Description:  The kept run test (#1144): draw_list_kept shows a plane through a run of tables kept in VDP1 VRAM and
#               called by draw_list_kept_add; draw_list_kept_one_by_one adds the same tables one by one; draw_list_kept.py
#               checks the two pictures are the same and the run's tables are the list's. The control is the run's
#               program over a draw_list.c that sorts the call as the nearest: the run is drawn over what is nearer than
#               it, and the script must fail on the picture.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(draw_list_kept
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST KEPT"
)

saturn_add_disc(draw_list_kept_one_by_one
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST KEPT ONE BY ONE"
)
target_compile_definitions(draw_list_kept_one_by_one PRIVATE KEPT_ONE_BY_ONE)

# The control's draw_list.c, made as draw_list_windows' copies are (its CMakeLists.txt says why each step).
get_filename_component(_draw_list "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_draw_list}")
set(_rule "_table_commit(count, depth); // the call")
file(READ "${_draw_list}" _source)
string(FIND "${_source}" "${_rule}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "draw_list_kept: the control's rule \"${_rule}\" is not in ${_draw_list}")
endif()
string(REPLACE "${_rule}" "_table_commit(count, 0); (void)depth;" _source "${_source}")
set(_copy "${CMAKE_CURRENT_BINARY_DIR}/draw_list_kept_control.c")
file(WRITE "${_copy}" "#undef NDEBUG\n${_source}")
set_source_files_properties("${_copy}" PROPERTIES
	COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_CURRENT_BINARY_DIR}/="
	INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
saturn_add_disc(draw_list_kept_control
	SOURCES main.c "${_copy}"
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST KEPT CONTROL"
)
