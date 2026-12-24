# Name:         CMakeLists.txt
# Description:  The level of the CD's sound (#1005): cdda_meter measures an audio track of known sines, CDDA_TRACK;
#               cdda_meter_off is the control, which never starts the meter. sdk/tests/cdda_meter.py writes the track,
#               builds and runs both.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(cdda_meter LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CDDA_TRACK)
	message(FATAL_ERROR "CDDA_TRACK is not set: the audio track's file (cdda_meter.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc cdda_meter cdda_meter_off)
	saturn_add_disc(${_disc}
		SOURCES main.c
		AUDIO_TRACKS "${CDDA_TRACK}"
		IP_TITLE "SATURN-FULLSET CDDA METER"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(cdda_meter_off PRIVATE METER_CONTROL)
