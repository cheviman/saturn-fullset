# Name:         CMakeLists.txt
# Description:  The scroll planes test (#122): main.c draws one scene of scenes.h a disc, planes_<n> with
#               PLANES_SCENE=<n>, through the 2D layer's planes (liblayer2d scroll_plane.h), and planes.py checks
#               each disc's VDP2 registers, VRAM, colour RAM and frame against what it works out from
#               scenes.h. The controls: planes_control_palette draws scene SCENE_CONTROL_SCENE with one map
#               entry's palette changed, and planes.py must fail on that entry's dots only;
#               planes_control_assert gives NBG2 2048 colours, which the layer must refuse with an assert. #125's:
#               planes_control_line moves one line scroll entry a dot (the run must fail on that row only),
#               planes_control_zoom_past and planes_control_screen_off ask a reduction the layer must refuse.
#               #309's: planes_control_cram2_2048 gives NBG0 2048 colours in colour RAM mode 2, which the layer
#               must refuse. #1143's: planes_control_wide skips a box's plane_map_update on the scene of 640 dots, and
#               the run must fail on that box only.
# Version:      0.3.0
# Created:      23-11-2026
# Modified:     28-12-2026 (0.3.0: the control of #1143); 22-12-2026 (0.2.0: planes_names, #944); 29-11-2026
# Author:       Sebastian Toyos

# scenes.h's SCENE_COUNT, read here so a scene added there gets its disc.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _planes_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _planes_count "${_planes_count}")
math(EXPR _planes_last "${_planes_count} - 1")

foreach(_scene RANGE ${_planes_last})
	saturn_add_disc(planes_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PLANES"
	)
	target_compile_definitions(planes_${_scene} PRIVATE PLANES_SCENE=${_scene})
endforeach()

# The pattern names of random maps in every format as the plane scrolls (#944), which names.py checks.
saturn_add_disc(planes_names
	SOURCES names.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET PLANES NAMES"
)

# What plane_map_update costs on a port's plane of two pages across (#1143), which update.py reads.
saturn_add_disc(planes_update
	SOURCES update.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET PLANES UPDATE"
)

foreach(_control IN ITEMS "palette=1" "assert=2" "line=3" "zoom_past=4" "screen_off=5" "cram2_2048=6" "wide=7")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(planes_control_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PLANES CONTROL"
	)
	target_compile_definitions(planes_control_${_control_name} PRIVATE PLANES_CONTROL=${_control_value})
endforeach()
