# Name:         CMakeLists.txt
# Description:  libmic3d's test (#109): main.c draws scene.h with libmic3d, one disc for each frame of
#               scene.h's scene_frames, and mic3d.py checks the command list each leaves in VDP1 VRAM, and
#               its frame, against its own projection of scene.h.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

# MIC3D_FRAME_INDEX picks the row of scene_frames the disc holds; mic3d.py --frame-index takes the same.
foreach(_index IN ITEMS 0 1 2)
	saturn_add_disc(mic3d_f${_index}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_f${_index} PRIVATE MIC3D_FRAME_INDEX=${_index})
endforeach()
