# Name:         CMakeLists.txt
# Description:  render_guard_set measured (#1124, main.c): mic3d_guard and mic3d_guard_split, the discs that draw the
#               road at the three limits and show the times, the master alone and split with the slave; and the still
#               ones, mic3d_guard_<scene><limit>, one place of a scene with a colour a face at one limit each, which
#               mic3d_guard.py compares (a scene's split one at 255 must draw the same commands as the master's, in the same order).
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

function(guard_disc name)
	saturn_add_disc(${name}
		SOURCES main.c
		LIBRARIES mic3d meter
		IP_TITLE "SATURN-FULLSET GUARD"
	)
	target_compile_definitions(${name} PRIVATE ${ARGN})
endfunction()

guard_disc(mic3d_guard GUARD_SPLIT=0)
guard_disc(mic3d_guard_split GUARD_SPLIT=1)

# main.c's SCENE_ numbers
set(_scene 0)
foreach(_name IN ITEMS cue lists lights)
	foreach(_limit IN ITEMS 1022 255 160)
		guard_disc(mic3d_guard_${_name}${_limit}
			GUARD_SPLIT=0 GUARD_SCENE=${_scene} GUARD_PLACE=4 GUARD_HOLD=${_limit})
	endforeach()
	guard_disc(mic3d_guard_${_name}255_split
		GUARD_SPLIT=1 GUARD_SCENE=${_scene} GUARD_PLACE=4 GUARD_HOLD=255)
	math(EXPR _scene "${_scene} + 1")
endforeach()
