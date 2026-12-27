# Name:         CMakeLists.txt
# Description:  A disc the player finishes with files of their own (#1099), the Saturn's half: player_disc_kit builds what
#               is given to players, with nothing of the ROM in it, and player_disc_disc the whole disc, with the
#               developer's own ROM. maker/ is the player's program, a project of the PC's compiler. README.md has
#               the commands.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(player_disc LANGUAGES C CXX ASM)

find_package(Janus REQUIRED)

set(TOWER_ROM "" CACHE FILEPATH "Your tower.rom: with it the whole disc can be built here")
set(TOWER_COLOURS "" CACHE FILEPATH "Your tower.pal")
set(TOWER_MAKER "" CACHE FILEPATH "The disc maker built from maker/, which writes the disc's files here too")

set(inputs "")
if(TOWER_ROM)
	list(APPEND inputs "rom=${TOWER_ROM}")
endif()
if(TOWER_COLOURS)
	list(APPEND inputs "colours=${TOWER_COLOURS}")
endif()
set(writer "")
if(TOWER_MAKER)
	set(writer WRITER "${TOWER_MAKER}" --write)
endif()
saturn_player_files(player_paths player_names LIST player_files.txt ${writer} INPUTS ${inputs})

saturn_add_disc(player_disc
	SOURCES main.c
	LIBRARIES layer2d
	FILES ${player_paths}
	PLAYER_FILES ${player_names}
	IP_TITLE "SATURN-FULLSET PLAYER DISC"
)
