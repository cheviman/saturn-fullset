# Name:         CMakeLists.txt
# Description:  Samples loaded into sound RAM by pieces (#1020): sound_pieces takes their room with
#               scsp_sound_sample_take() and writes them with scsp_sound_sample_write(). sound_pieces_whole loads the
#               same ones with scsp_sound_sample_load(), and sound_pieces_shifted is the control, one piece of each a
#               sample before its place. sdk/tests/sound_pieces.py builds and runs the three.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sound_pieces LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sound_pieces sound_pieces_whole sound_pieces_shifted)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND PIECES"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Wall -Wextra -Werror)
endforeach()
target_compile_definitions(sound_pieces_whole PRIVATE SOUND_PIECES_WHOLE)
target_compile_definitions(sound_pieces_shifted PRIVATE SOUND_PIECES_SHIFTED)
