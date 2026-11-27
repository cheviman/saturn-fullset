# Name:         CMakeLists.txt
# Description:  The rotation planes test (#124): main.c draws one scene of scenes.h a disc, rotation_<n> with
#               ROTATION_SCENE=<n>, through the 2D layer's rotation planes (liblayer2d rotation_plane.h), and
#               rotation.py checks each disc's VDP2 registers, VRAM, colour RAM and frame against what it works out
#               from scenes.h. The control: rotation_control_transposed draws scene SCENE_CONTROL_SCENE with the
#               matrix transposed, and rotation.py must fail on the table and the frame; #131's controls draw scene
#               10 without RAXSTRE and scene 11 without RAKLCE, and must fail on the frame.
# Version:      0.1.0
# Created:      24-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

# scenes.h's SCENE_COUNT, read here so a scene added there gets its disc.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _rotation_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _rotation_count "${_rotation_count}")
math(EXPR _rotation_last "${_rotation_count} - 1")

foreach(_scene RANGE ${_rotation_last})
	saturn_add_disc(rotation_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET ROTATION"
	)
	target_compile_definitions(rotation_${_scene} PRIVATE ROTATION_SCENE=${_scene})
endforeach()

saturn_add_disc(rotation_control_transposed
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET ROTATION CONTROL"
)
target_compile_definitions(rotation_control_transposed PRIVATE ROTATION_CONTROL=1)

# #131's controls: scene 10 without RAXSTRE, scene 11 without RAKLCE.
foreach(_control IN ITEMS "reread_off=2" "lines_off=3")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(rotation_control_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET ROTATION CONTROL"
	)
	target_compile_definitions(rotation_control_${_control_name} PRIVATE ROTATION_CONTROL=${_control_value})
endforeach()
