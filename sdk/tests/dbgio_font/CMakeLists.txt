# Name:         CMakeLists.txt
# Description:  The default font by its public name (#1028): main.c draws a line with dbgio_font_default_get's dots in a
#               VDP2 bitmap, dbgio never started. dbgio_font.py builds it from a reference build of the sdk, runs it on
#               the native emulator and compares the picture with letters drawn there and font/default_font.c's bytes.
# Version:      0.1.1
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(dbgio_font LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(dbgio_font
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DBGIO FONT"
)
