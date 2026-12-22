# Name:         CMakeLists.txt
# Description:  The programs of sdk/tests/host.py (#27), built with the PC's compiler and Janus's host component:
#               EMBER TIDE, the sample as it is, with its variables written at the run's end (ember_state.c); and
#               math.c, a line of hash for each of gamemath's functions. With SATURN_SDK, the repository's sdk/ and its
#               toolchain, it builds math.c's disc instead: the same lines worked out by an SH-2.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)

if(SATURN_SDK)
	project(host_math LANGUAGES C ASM)
	add_subdirectory("${SATURN_SDK}" sdk)
	saturn_add_disc(host_math SOURCES math.c IP_TITLE "HOST MATH")
	return()
endif()

project(host_tests LANGUAGES C)
get_filename_component(_sdk "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

if(Janus_DIR)
	find_package(Janus REQUIRED COMPONENTS host)
else()
	# The repository's own, with nothing built or installed but the host tools (SATURN_HOST_TOOLS).
	set(SATURN_HOST_DIR "${_sdk}/host")
	set(SATURN_HOST_JANUS_DIR "${_sdk}/janus")
	include("${_sdk}/cmake/saturn_host.cmake")
endif()

set(_ember "${_sdk}/samples/ember_tide")
saturn_add_host(ember_tide_host SOURCES "${_ember}/main.c" ember_state.c LIBRARIES game2d)
target_include_directories(ember_tide_host PRIVATE "${_ember}")
foreach(_sprite IN ITEMS "player 32x24" "shot 16x8" "charge 32x32" "bullet 8x8" "gull 32x16" "mine 24x24" "ray 32x24"
		"item 16x16" "boss 96x96")
	separate_arguments(_sprite)
	list(GET _sprite 0 _name)
	list(GET _sprite 1 _frame)
	saturn_add_asset(ember_tide_host "${_ember}/${_name}.png" FORMAT sprite4 FRAME ${_frame})
endforeach()
saturn_add_asset(ember_tide_host "${_ember}/explosion.png" FORMAT sprite8 FRAME 32x32)
saturn_add_asset(ember_tide_host "${_ember}/boss_arm.png" FORMAT sprite4)
saturn_add_asset(ember_tide_host "${_ember}/logo.png" FORMAT sprite4)
foreach(_map IN ITEMS sky_far sea cliffs fog water)
	saturn_add_asset(ember_tide_host "${_ember}/${_map}.png" FORMAT tile4)
endforeach()
saturn_add_asset(ember_tide_host "${_ember}/title.png" FORMAT tile8)
saturn_add_asset(ember_tide_host "${_ember}/shot.wav" FORMAT pcm NAME shot_snd)
saturn_add_asset(ember_tide_host "${_ember}/charge.wav" FORMAT pcm NAME charge_snd)
saturn_add_asset(ember_tide_host "${_ember}/boom.wav" FORMAT pcm NAME boom)
saturn_add_asset(ember_tide_host "${_ember}/hit.wav" FORMAT pcm NAME hit)
saturn_add_asset(ember_tide_host "${_ember}/item.wav" FORMAT pcm NAME item_snd)
saturn_add_asset(ember_tide_host "${_ember}/title.mid" FORMAT song NAME title_song SOUNDFONT "${_ember}/ember.sf2")
saturn_add_asset(ember_tide_host "${_ember}/tide.mid" FORMAT song NAME tide SOUNDFONT "${_ember}/ember.sf2")
saturn_add_asset(ember_tide_host "${_ember}/over.mid" FORMAT song NAME over SOUNDFONT "${_ember}/ember.sf2")

saturn_add_host(host_math SOURCES math.c)
# host.py --control: fix16_mul rounded where the SH-2 truncates, so that one line has to differ.
saturn_add_host(host_math_control SOURCES math.c)
target_compile_definitions(host_math_control PRIVATE HOST_MATH_CONTROL)
