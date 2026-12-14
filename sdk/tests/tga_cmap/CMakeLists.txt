# Name:         CMakeLists.txt
# Description:  libtga's colour-mapped decode (#769, #770): main.c decodes make_images.py's two images for each
#               transparent colour and prints what came out over the master's SCI; tga_cmap.py builds this project from
#               a reference build of the sdk, runs the disc on the native emulator and checks every pixel against the
#               image file.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(tga_cmap LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(tga_cmap
	SOURCES main.c
	LIBRARIES tga
	BUILTIN_ASSETS
		colours16.tga colours16_tga
		colours17.tga colours17_tga
	IP_TITLE "SATURN-FULLSET TGA CMAP"
)
