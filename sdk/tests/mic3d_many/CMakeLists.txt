# Name:         CMakeLists.txt
# Description:  libmic3d on a scene of many small meshes (#1125, #1140, main.c): mic3d_many, the timed disc (it shows
#               its table on a console), mic3d_many_light, _cue, _guard and _pieces, which check the list with other
#               settings, mic3d_many_call, which calls libmic3d while a list is posted, and the controls, a batch.c
#               with a line changed, which mic3d_many.py's check must see: mic3d_many_short joins a face less of each of the slave's meshes, mic3d_many_noredo leaves out the meshes the slave can't do
#               whole in place of having the master draw them, mic3d_many_postshort posts a mesh less than it was
#               given, mic3d_many_takeshort joins a mesh less of those the master takes at the wait. mic3d_many.py runs them.
# Version:      0.3.0
# Created:      28-12-2026
# Modified:     29-12-2026 (0.3.0: the meshes taken at the wait, #1158);
#               29-12-2026 (0.2.0: the posted list, #1140)
# Author:       Sebastian Toyos

function(many_disc name)
	saturn_add_disc(${name}
		SOURCES main.c ${ARGN}
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MANY"
	)
endfunction()

many_disc(mic3d_many)

# main.c's SCENE_ numbers
set(_scene 1)
foreach(_name IN ITEMS light cue guard pieces)
	many_disc(mic3d_many_${_name})
	target_compile_definitions(mic3d_many_${_name} PRIVATE MANY_SCENE=${_scene})
	math(EXPR _scene "${_scene} + 1")
endforeach()

many_disc(mic3d_many_call)
target_compile_definitions(mic3d_many_call PRIVATE MANY_CALL)

set(_batch_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d/batch.c")
file(READ "${_batch_source}" _batch)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_batch_source}")
function(many_control name scene line wrong)
	string(FIND "${_batch}" "${line}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "${name}: ${_batch_source} has no '${line}' to change")
	endif()
	string(REPLACE "${line}" "${wrong}" _copy "${_batch}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.c" CONTENT "${_copy}" @ONLY NEWLINE_STYLE UNIX)
	many_disc(${name} "${CMAKE_CURRENT_BINARY_DIR}/${name}.c")
	target_compile_definitions(${name} PRIVATE MANY_SCENE=${scene})
	target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libmic3d")
endfunction()

many_control(mic3d_many_short 0 "const uint32_t count = result->count;"
	"const uint32_t count = result->count - (result->count != 0); /* mic3d_many_short */")
# The guard's scene, whose turned Gouraud faces the slave leaves to the master: not redrawn, the list differs
# (a mesh left out rather than joined with its records for the master, which the join can't take without the mesh)
many_control(mic3d_many_noredo 3 "result->redo = redo;"
	"result->redo = 0; result->count *= (redo == 0); /* mic3d_many_noredo */")
many_control(mic3d_many_postshort 0 "const uint32_t count = _list.count;"
	"const uint32_t count = _list.count - 1; /* mic3d_many_postshort */")
many_control(mic3d_many_takeshort 0 "for (uint32_t i = first; i < total; i++) {"
	"for (uint32_t i = first + (first < total); i < total; i++) { /* mic3d_many_takeshort */")
