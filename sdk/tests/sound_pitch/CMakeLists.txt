# Name:         CMakeLists.txt
# Description:  A slot's pitch changed while it plays (#999): sound_pitch changes it with scsp_sound_pitch_set() and
#               scsp_sound_changes_set(). sound_pitch_replay is the control: what a program did without them, the
#               sample played again at each new pitch. sdk/tests/sound_pitch.py builds and runs both.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sound_pitch LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sound_pitch sound_pitch_replay)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND PITCH"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sound_pitch_replay PRIVATE SOUND_PITCH_REPLAY)
