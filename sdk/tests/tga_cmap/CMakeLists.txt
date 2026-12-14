# Name:         CMakeLists.txt
# Description:  libtga's decode (#769, #770, #775, #776, #777): main.c decodes make_images.py's images and one it
#               builds, and prints what came out over the master's SCI; tga_cmap.py builds this project from a reference
#               build of the sdk, runs the disc on the native emulator and checks every pixel against the image file.
# Version:      0.2.0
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
		map15.tga map15_tga
		map16.tga map16_tga
		odd.tga odd_tga
		true16.tga true16_tga
		rle16.tga rle16_tga
	IP_TITLE "SATURN-FULLSET TGA CMAP"
)
