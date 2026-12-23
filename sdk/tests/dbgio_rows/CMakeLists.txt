# Name:         CMakeLists.txt
# Description:  dbgio's flush of the changed rows (#952): main.c prints with both VDP2 devices and reads the page back
#               from VRAM over the master's SCI; dbgio_rows.py builds this project from a reference build of the sdk and
#               runs the disc on the native emulator. With the sdk before #952, which sends the whole page, the
#               sentinel cases fail.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(dbgio_rows LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(dbgio_rows
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO ROWS"
)
