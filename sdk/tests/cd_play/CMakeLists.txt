# Name:         CMakeLists.txt
# Description:  How long a Play takes before its first sector, by where the pickup is (#833): a disc whose data track
#               reaches about 50 minutes (FAR.BIN, which sdk/tests/cd_play.py writes), that times Plays from a pause
#               after a read at several distances, forward and back, and while the drive plays, with the Plays after
#               the spin-up and after Auth Device as its controls. sdk/tests/cd_play.py configures it, runs it and
#               prints the record.
# Version:      0.1.0
# Created:      16-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_play -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DCD_PLAY_DATA=<folder with FAR.BIN>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_play LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CD_PLAY_DATA OR NOT EXISTS "${CD_PLAY_DATA}/FAR.BIN")
	message(FATAL_ERROR "CD_PLAY_DATA is not a folder holding FAR.BIN: sdk/tests/cd_play.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# No control disc: the controls are on the disc itself (the Plays after the spin-up and after Auth Device, whose
# console answer cd_auth measured), and the disc judges nothing else.
saturn_add_disc(cd_play
	SOURCES main.c
	FILES "${CD_PLAY_DATA}/FAR.BIN"
	IP_TITLE "SATURN-FULLSET CD PLAY"
)
