# Name:         CMakeLists.txt
# Description:  The editors sample (#691): a village made in Tiled, a cave made in LDtk and a hero made in Aseprite, whose
#               files the build converts as they are: the layers, the objects, what is solid, the frames and the tags.
#               editors_png is the same program with every picture from the PNG of it instead, and editors.py checks that
#               both draw the same frames, and that each frame of the hero lasts what the file says. editors_moved is the
#               control: hero_moved.png, one dot of one frame changed.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

function(editors_disc name)
	saturn_add_disc(${name}
		SOURCES main.c
		LIBRARIES game2d
		IP_TITLE "SATURN-FULLSET EDITORS"
	)
	# The tables have no PNG to come from.
	saturn_add_asset(${name} village.tmj FORMAT objects LAYER things NAME village_things)
	saturn_add_asset(${name} village.tmj FORMAT grid LAYER ground NAME village_grid)
	saturn_add_asset(${name} caves.ldtk FORMAT objects LEVEL Cave NAME cave_things)
	saturn_add_asset(${name} caves.ldtk FORMAT grid LEVEL Cave NAME cave_grid)
	saturn_add_asset(${name} hero.aseprite FORMAT animation NAME hero_moves)
endfunction()

editors_disc(editors)
# PLANE 1x1: the build fails if the village grows past the 512x512 dots of a page.
saturn_add_asset(editors village.tmj FORMAT tile4 PLANE 1x1 LAYER ground NAME village_ground)
saturn_add_asset(editors village.tmj FORMAT tile4 PLANE 1x1 LAYER decor NAME village_decor)
saturn_add_asset(editors caves.ldtk FORMAT tile8 CELL 16 PLANE 1x1 LEVEL Cave NAME cave)
saturn_add_asset(editors hero.aseprite FORMAT sprite4)

foreach(_pair IN ITEMS "editors_png hero.png" "editors_moved hero_moved.png")
	separate_arguments(_pair)
	list(GET _pair 0 _disc)
	list(GET _pair 1 _hero)
	editors_disc(${_disc})
	saturn_add_asset(${_disc} village_ground.png FORMAT tile4)
	saturn_add_asset(${_disc} village_decor.png FORMAT tile4)
	saturn_add_asset(${_disc} cave.png FORMAT tile8 CELL 16)
	saturn_add_asset(${_disc} ${_hero} FORMAT sprite4 FRAME 16x16 NAME hero)
endforeach()
