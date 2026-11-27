# Name:         CMakeLists.txt
# Description:  libmic3d's test (#109): main.c draws scene.h with libmic3d, one disc for each frame of
#               scene.h's scene_frames, and mic3d.py checks the command list each leaves in VDP1 VRAM, and
#               its frame, against its own projection of scene.h. The lit discs (#110) light the scene, one
#               for each row of scene.h's scene_light_cases. The near discs (#112) add a floor cut by the near
#               plane, one for each row of scene_near_cases. The gst_wait discs (#113) are gst_put_wait's
#               test, gst_wait.c, before any gst_put and after one. The pool discs (#144) light the scene with
#               a pool of Gouraud tables one short of what it needs, exactly what it needs, and (#148) with no
#               light_gst_set call at all, one for each row of scene_pool_cases.
# Version:      0.5.0
# Created:      21-11-2026
# Modified:     27-11-2026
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

# MIC3D_LIGHT_CASE picks the row of scene_light_cases the disc lights the scene with; mic3d.py
# --light-case takes the same. The frame is scene.h's SCENE_LIGHT_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4)
	saturn_add_disc(mic3d_light${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_light${_case} PRIVATE MIC3D_LIGHT_CASE=${_case})
endforeach()

# MIC3D_NEAR_CASE picks the row of scene_near_cases (#112): the scene and the near floor at the row's z,
# lit by the row's light case or by none; mic3d.py --near-case takes the same. The frame is scene.h's
# SCENE_NEAR_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2 3 4 5)
	saturn_add_disc(mic3d_near${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_near${_case} PRIVATE MIC3D_NEAR_CASE=${_case})
endforeach()

# gst_put_wait's test (#113): GST_WAIT_CASE picks gst_wait.h's case, before any gst_put (it must return) or
# after one from low work RAM (it must wait on CPU DMAC channel 0); gst_wait.py --case takes the same.
foreach(_case IN ITEMS 0 1)
	saturn_add_disc(mic3d_gst_wait${_case}
		SOURCES gst_wait.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_gst_wait${_case} PRIVATE GST_WAIT_CASE=${_case})
endforeach()

# MIC3D_POOL_CASE picks the row of scene_pool_cases (#144): the light case and the size of the pool of
# Gouraud tables light_gst_set is handed, or SCENE_POOL_UNSET for no light_gst_set call (#148); mic3d.py
# --pool-case takes the same. The frame is scene.h's SCENE_LIGHT_FRAME_INDEX.
foreach(_case IN ITEMS 0 1 2)
	saturn_add_disc(mic3d_pool${_case}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D"
	)
	target_compile_definitions(mic3d_pool${_case} PRIVATE MIC3D_POOL_CASE=${_case})
endforeach()
