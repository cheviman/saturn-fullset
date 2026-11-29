# Name:         CMakeLists.txt
# Description:  The gradation test (#308): main.c draws one scene of scenes.h a disc, gradation_<n> with
#               GRADATION_SCENE=<n>, and gradation.py checks each disc's frame against the one it works out from
#               scenes.h.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# scenes.h's SCENE_COUNT, read here so a scene added there gets its disc.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _gradation_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _gradation_count "${_gradation_count}")
math(EXPR _gradation_last "${_gradation_count} - 1")

foreach(_scene RANGE ${_gradation_last})
	saturn_add_disc(gradation_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET GRADATION"
	)
	target_compile_definitions(gradation_${_scene} PRIVATE GRADATION_SCENE=${_scene})
endforeach()
