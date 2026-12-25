# Name:         CMakeLists.txt
# Description:  The disc of sdk/tests/disc_many.py (#1053), built with an installed Janus: every file of DISC_MANY_DATA
#               in its root, one of them a player's, so the kit has the same long list.
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(disc_many LANGUAGES C CXX ASM)

find_package(Janus REQUIRED)

file(GLOB _files "${DISC_MANY_DATA}/*")
saturn_add_disc(disc_many
	SOURCES ../disc_kit/main.c
	FILES ${_files}
	PLAYER_FILES F000.BIN
	IP_TITLE "SATURN-FULLSET DISC MANY"
)
