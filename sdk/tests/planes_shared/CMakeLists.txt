# Name:         CMakeLists.txt
# Description:  The test of two screens that read the same characters (#1057): main.c shows NBG0 and NBG1 over one set
#               of 256 KB of tiles, planned by liblayer2d's plane_banks_set, and planes_shared.py checks the cycle
#               patterns and the frame. planes_shared_control_apart shares nothing and must stop on the assert;
#               planes_shared_control_unread leaves NBG1's character reads out, and its frame must fail. layer.c is
#               the same through plane_layer_set (#1067): planes_shared_layer, _layer_tail with a set that ends in the
#               middle of a bank, and two that must stop on an assert, _layer_apart and _layer_later. game.c is the
#               same through libgame2d's loadTileMap (#1074): planes_shared_game, and planes_shared_game_apart, which
#               must stop on the assert.
# Version:      0.3.0
# Created:      26-12-2026
# Modified:     26-12-2026 (0.3.0: libgame2d's maps, #1074; 0.2.0: the 2D layer's planes, #1067)
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS "planes_shared=0" "planes_shared_control_apart=1" "planes_shared_control_unread=2")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _control)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PLANES SHARED"
	)
	target_compile_definitions(${_name} PRIVATE PLANES_SHARED_CONTROL=${_control})
endforeach()

foreach(_disc IN ITEMS "planes_shared_layer=0" "planes_shared_layer_tail=1" "planes_shared_layer_apart=2"
		"planes_shared_layer_later=3")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _case)
	saturn_add_disc(${_name}
		SOURCES layer.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PLANES SHARED"
	)
	target_compile_definitions(${_name} PRIVATE PLANES_LAYER_CASE=${_case})
endforeach()

foreach(_disc IN ITEMS "planes_shared_game=0" "planes_shared_game_apart=1")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _apart)
	saturn_add_disc(${_name}
		SOURCES game.c
		LIBRARIES game2d
		IP_TITLE "SATURN-FULLSET PLANES SHARED"
	)
	target_compile_definitions(${_name} PRIVATE PLANES_GAME_APART=${_apart})
endforeach()
