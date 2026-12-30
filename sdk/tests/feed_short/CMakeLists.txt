# Name:         CMakeLists.txt
# Description:  The discs of the test of feeds with short blocks (#1221): feed_short_0 to _3, each with one of its four
#               voices heard, and feed_short_ca, the control, whose driver follows them by CA as it follows a feed of
#               4,096-sample blocks. sdk/tests/feed_short.py makes the sounds in FEED_SHORT_SOUNDS, builds and runs them.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(feed_short_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT FEED_SHORT_SOUNDS)
	message(FATAL_ERROR "FEED_SHORT_SOUNDS is not set: the folder with feed_short.py's sounds")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc 0 1 2 3 ca)
	saturn_add_disc(feed_short_${_disc}
		SOURCES main.c
		LIBRARIES codec
		IP_TITLE "SATURN-FULLSET FEED SHORT"
	)
	foreach(_voice 0 1 2 3)
		saturn_add_asset(feed_short_${_disc} "${FEED_SHORT_SOUNDS}/v${_voice}.wav" FORMAT qoa NAME snd_v${_voice})
	endforeach()
	target_compile_options(feed_short_${_disc} PRIVATE -Werror)
	if(_disc STREQUAL "ca")
		target_compile_definitions(feed_short_${_disc} PRIVATE FS_SOLO=0)
		saturn_add_sound_driver(feed_short_${_disc} COMPILE_OPTIONS -DSOUND_DRIVER_TEST_FEED_BY_CA)
	else()
		target_compile_definitions(feed_short_${_disc} PRIVATE FS_SOLO=${_disc})
		saturn_add_sound_driver(feed_short_${_disc})
	endif()
endforeach()
