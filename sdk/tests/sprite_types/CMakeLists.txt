# Name:         CMakeLists.txt
# Description:  The sprites-over-planes test (#126): main.c draws one scene of scenes.h a disc, sprite_types_<n> with
#               SPRITE_TYPES_SCENE=<n>, two planes and a sprite type's sprites (liblayer2d sprite_format.h), and
#               sprite_types.py checks each disc's registers, command tables and frame against what it works out
#               from scenes.h. The controls: sprite_types_control_level draws one sprite a level higher, and the
#               script must fail on its dots only; sprite_types_control_none_fits asks what no type holds, and the
#               layer must stop with its assert.
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

# scenes.h's SCENE_COUNT, read here so a scene added there gets its disc.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scenes.h" _st_count REGEX "^#define SCENE_COUNT [0-9]+$")
string(REGEX REPLACE "^#define SCENE_COUNT ([0-9]+)$" "\\1" _st_count "${_st_count}")
math(EXPR _st_last "${_st_count} - 1")

foreach(_scene RANGE ${_st_last})
	saturn_add_disc(sprite_types_${_scene}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SPRITE TYPES"
	)
	target_compile_definitions(sprite_types_${_scene} PRIVATE SPRITE_TYPES_SCENE=${_scene})
endforeach()

foreach(_control IN ITEMS "level=1" "none_fits=2")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(sprite_types_control_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SPRITE TYPES CONTROL"
	)
	target_compile_definitions(sprite_types_control_${_control_name} PRIVATE SPRITE_TYPES_CONTROL=${_control_value})
endforeach()
