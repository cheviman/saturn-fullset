# Name:         CMakeLists.txt
# Description:  The disc of sdk/tests/disc_kit (#918), built with an installed Janus: two of its FILES are a
#               player's (PLAYER_FILES), so disc_kit_kit builds its kit without them and disc_kit_disc the disc
#               with them; full ISO 9660 names, a folder, a packed file two audio tracks and the files' order,
#               all of which the kit must carry. sdk/tests/disc_kit.py writes the files into DISC_KIT_DATA and builds both.
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     24-12-2026 (0.2.0: DISC_ORDER, #912); 21-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/disc_kit -B <build> -G Ninja --toolchain <prefix>/share/janus/cmake/sh2eb-elf.cmake
#   	-DJanus_DIR=<prefix>/share/janus/cmake -DDISC_KIT_DATA=<folder>

cmake_minimum_required(VERSION 3.21)
project(disc_kit LANGUAGES C CXX ASM)

find_package(Janus REQUIRED)

if(NOT DISC_KIT_DATA OR NOT IS_DIRECTORY "${DISC_KIT_DATA}/kit")
	message(FATAL_ERROR "DISC_KIT_DATA is not the folder sdk/tests/disc_kit.py writes")
endif()

saturn_add_disc(disc_kit
	SOURCES main.c
	# GAME.DAT is the game's own; the two after it are the player's, which aren't there when the kit is built.
	FILES "${DISC_KIT_DATA}/kit/GAME.DAT" "${DISC_KIT_DATA}/player/PLAYER.BIN" "${DISC_KIT_DATA}/player/player_long_name.dat"
	PLAYER_FILES PLAYER.BIN player_long_name.dat
	FOLDERS "${DISC_KIT_DATA}/kit/levels"
	COMPRESSED "${DISC_KIT_DATA}/kit/PACKED.DAT"
	AUDIO_TRACKS "${DISC_KIT_DATA}/kit/one.raw" "${DISC_KIT_DATA}/kit/two.raw"
	ISO9660_FULL_NAMES
	# One by its path on the disc, a player's one and a packed one by their files (#912).
	DISC_ORDER levels/sub/stage2.bin "${DISC_KIT_DATA}/player/PLAYER.BIN" "${DISC_KIT_DATA}/kit/PACKED.DAT"
	IP_TITLE "SATURN-FULLSET DISC KIT"
)
