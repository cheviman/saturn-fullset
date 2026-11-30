# Name:         CMakeLists.txt
# Description:  The sound disc for the console (#13): one program that plays, part by part, Janus's sound driver's
#               PCM samples (the pcm sample's two tones), a long sample through its ring (the stream sample's
#               long8.wav), the disc's audio track through the SCSP's external input, and a song from a .mid and
#               its .sf2 (the song test's), with what to hear on the screen. sdk/tests/sound_console.py writes the
#               audio track, configures it, runs the disc on the native emulator and checks its audio; with --keep
#               the disc stays for the SAROO's SD card.
# Version:      0.1.1
# Created:      27-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/song is: the driver needs the 68000's toolchain, which the SDK's own build
# doesn't.
#   cmake -S sdk/tests/sound_console -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DSOUND_CONSOLE_TRACK=<file>

cmake_minimum_required(VERSION 3.21)
project(sound_console_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT SOUND_CONSOLE_TRACK)
	message(FATAL_ERROR "SOUND_CONSOLE_TRACK is not set: the audio track's file (sound_console.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The sounds are the ones the other sound programs already play and check: nothing new to trust here.
set(_pcm "${SATURN_SDK}/samples/pcm")
set(_stream "${SATURN_SDK}/samples/stream")
set(_song "${SATURN_SDK}/tests/song")

saturn_add_disc(sound_console
	SOURCES main.c
	AUDIO_TRACKS "${SOUND_CONSOLE_TRACK}"
	IP_TITLE "SATURN-FULLSET SOUND"
)
saturn_add_sound_driver(sound_console)
saturn_add_asset(sound_console "${_pcm}/tone16.wav" FORMAT pcm)
saturn_add_asset(sound_console "${_pcm}/tone8.wav" FORMAT pcm)
saturn_add_asset(sound_console "${_stream}/long8.wav" FORMAT pcm)
saturn_add_asset(sound_console "${_song}/song.mid" FORMAT song NAME song SOUNDFONT "${_song}/song.sf2")
