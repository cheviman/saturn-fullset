# Name:         CMakeLists.txt
# Description:  Sprites that stand in the scene (#1176): mic3d_sprites draws them five ways, and two controls whose lists
#               must differ: mic3d_sprites_side has one side of one sprite a unit further, mic3d_sprites_less posts a
#               sprite less. mic3d_sprites.py runs and checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

# main.c's SPRITES_WRONG
set(_wrong_mic3d_sprites 0)
set(_wrong_mic3d_sprites_side 1)
set(_wrong_mic3d_sprites_less 2)

foreach(_disc IN ITEMS mic3d_sprites mic3d_sprites_side mic3d_sprites_less)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D SPRITES"
	)
	target_compile_definitions(${_disc} PRIVATE SPRITES_WRONG=${_wrong_${_disc}})
endforeach()
