# Name:         CMakeLists.txt
# Description:  A lit room of 16 colours drawn both ways (light_tables.c): light_tables, satasset's light in Gouraud tables
#               on the left and multiplied into lookup tables too on the right (#1245); light_tables_control, the right one
#               without them, which light_tables.py must refuse; and light_shade, the right one with the ambient darkened
#               where the room stands round a corner (#1247), to look at.
# Version:      0.1.0
# Created:      30-12-2026
# Author:       Sebastian Toyos

set(_room "${CMAKE_CURRENT_SOURCE_DIR}/../mic3d/lamps_room.obj")
set(_lamps "${CMAKE_CURRENT_SOURCE_DIR}/../mic3d/lamps_room.txt")

function(light_disc name)
	saturn_add_disc(${name}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET LIGHT TABLES"
	)
	saturn_add_asset(${name} "${_room}" FORMAT mesh NAME room_left COLORS 16 LAMPS "${_lamps}")
	saturn_add_asset(${name} "${_room}" FORMAT mesh NAME room_right COLORS 16 LAMPS "${_lamps}" ${ARGN})
endfunction()

light_disc(light_tables LIGHT_TABLES 64)
light_disc(light_tables_control)
light_disc(light_shade OCCLUSION 16)
