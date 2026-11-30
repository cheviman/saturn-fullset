# Name:         CMakeLists.txt
# Description:  The codecs test's host half (#50): a program per decoder, which decodes a file with the same sources
#               as its disc, for the samples to check the disc's against and to listen to; and the program that
#               measures a decoded sound against its original. sdk/tests/audio_codecs.py builds and runs them.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

#   cmake -S sdk/tests/codecs/host -B <build> -DCODECS_TREMOR=<tremor> -DCODECS_OGG=<libogg> -DCODECS_DR_LIBS=<dr_libs>

cmake_minimum_required(VERSION 3.21)
project(codecs_host LANGUAGES C)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../decoders.cmake")

set(ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../tools/asset")

add_executable(quality quality.c "${ASSET_DIR}/audio.c")
set(_programs quality)
foreach(_decoder IN LISTS CODECS_DECODERS)
	add_executable(decode_${_decoder} decode.c "${ASSET_DIR}/audio.c")
	codecs_add_decoder(decode_${_decoder} ${_decoder})
	list(APPEND _programs decode_${_decoder})
endforeach()
foreach(_program IN LISTS _programs)
	target_include_directories(${_program} PRIVATE "${ASSET_DIR}")
	if(MSVC)
		target_compile_definitions(${_program} PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
	else()
		target_link_libraries(${_program} PRIVATE m)
	endif()
	# One place whatever the generator, so the script finds them.
	set_target_properties(${_program} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin")
endforeach()
