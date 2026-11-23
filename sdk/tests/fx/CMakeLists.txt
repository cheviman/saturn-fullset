# Name:         CMakeLists.txt
# Description:  The fades and windows test (#127): main.c draws one scene of scenes.h a disc, fx_<n> with
#               FX_SCENE=<n>, and fx.py checks each disc's frame against the one it works out from scenes.h. The
#               control disc draws scene SCENE_CONTROL_SCENE with W0 one dot wider, and fx.py must fail on that
#               column only.
# Version:      0.1.0
# Created:      23-11-2026
# Modified:     23-11-2026
# Author:       Sebastian Toyos

# scenes.h's SCENE_COUNT, read here so a scene added there gets its disc.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _fx_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _fx_count "${_fx_count}")
math(EXPR _fx_last "${_fx_count} - 1")

foreach(_scene RANGE ${_fx_last})
	saturn_add_disc(fx_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET FX"
	)
	target_compile_definitions(fx_${_scene} PRIVATE FX_SCENE=${_scene})
endforeach()

# The control: main.c's FX_CONTROL_WIDER, which draws scene SCENE_CONTROL_SCENE.
saturn_add_disc(fx_control_wider
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET FX CONTROL"
)
target_compile_definitions(fx_control_wider PRIVATE FX_CONTROL=1)
