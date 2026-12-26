# Name:         CMakeLists.txt
# Description:  Several slots started at the same sample (#1064): sound_together plays the parts of a sound with
#               scsp_sound_play_together(). sound_together_apart is the control: the same parts with a scsp_sound_play()
#               each. sdk/tests/sound_together.py builds and runs both.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sound_together LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sound_together sound_together_apart)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND TOGETHER"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sound_together_apart PRIVATE SOUND_TOGETHER_APART)
