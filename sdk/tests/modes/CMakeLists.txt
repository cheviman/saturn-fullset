# Name:         CMakeLists.txt
# Description:  The display modes test (#128): main.c draws one scene of scenes.h a disc, modes_<n> with
#               MODES_SCENE=<n>, in that scene's display mode, and modes.py checks each disc's frame against what it
#               works out from scenes.h (the PAL scenes on a PAL console). The controls: modes_control_rgb,
#               modes_control_exclusive and modes_control_pal256 ask what the layer must refuse.
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _modes_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _modes_count "${_modes_count}")
math(EXPR _modes_last "${_modes_count} - 1")

foreach(_scene RANGE ${_modes_last})
	saturn_add_disc(modes_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET MODES"
	)
	target_compile_definitions(modes_${_scene} PRIVATE MODES_SCENE=${_scene})
endforeach()

foreach(_control IN ITEMS "rgb=1" "exclusive=2" "pal256=3")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(modes_control_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET MODES CONTROL"
	)
	target_compile_definitions(modes_control_${_control_name} PRIVATE MODES_CONTROL=${_control_value})
endforeach()
