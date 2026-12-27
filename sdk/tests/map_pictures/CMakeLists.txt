# Name:         CMakeLists.txt
# Description:  The test of several pictures converted into one tile set (#1077): map_pictures has hills.png and
#               trees.png in one saturn_add_asset, and map_pictures_apart, the control, each in its own.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS map_pictures map_pictures_apart)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES game2d
		IP_TITLE "SATURN-FULLSET MAP PICTURES"
	)
endforeach()
saturn_add_asset(map_pictures hills.png FORMAT tile4 MAPS trees trees.png)
saturn_add_asset(map_pictures_apart hills.png FORMAT tile4)
saturn_add_asset(map_pictures_apart trees.png FORMAT tile4)
target_compile_definitions(map_pictures_apart PRIVATE MAP_PICTURES_APART=1)
