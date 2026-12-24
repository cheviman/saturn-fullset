# Name:         CMakeLists.txt
# Description:  The video sample (#400): INTRO.SVD, made at build time by satvideo (saturn_video_file) from a
#               movie that needs no download: a zoom into the Mandelbrot set, which ffmpeg draws, with 8 s of the music
#               sample's music.wav. main.c plays it from the disc (codec/video_play.h). sdk/CMakeLists.txt adds this
#               folder only when the 68k toolchain is there (saturn_m68k_found). Without ffmpeg on PATH it isn't built.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

find_program(SATURN_FFMPEG ffmpeg)
if(NOT SATURN_FFMPEG)
	message(STATUS "samples/video not built: it needs ffmpeg on PATH")
	return()
endif()

# A few seconds: satvideo takes about 4 minutes of one core per minute of picture, 45 s with 8 or more (#987).
set(_seconds 8)
set(_movie "${CMAKE_CURRENT_BINARY_DIR}/intro.mkv")
set(_music "${CMAKE_CURRENT_SOURCE_DIR}/../music/music.wav")
add_custom_command(OUTPUT "${_movie}"
	COMMAND "${SATURN_FFMPEG}" -v error -y
		-f lavfi -i "mandelbrot=size=320x224:rate=15:end_scale=0.002"
		-i "${_music}"
		-t ${_seconds} -c:v ffv1 -c:a pcm_s16le "${_movie}"
	DEPENDS "${_music}"
	VERBATIM
)

# 170 KB/s with its sound leaves a 2x drive some margin (codec/video_play.h).
saturn_video_file(_video "${_movie}" NAME INTRO.SVD FORMAT p8 RATE 170)

saturn_add_disc(video
	SOURCES main.c
	LIBRARIES codec
	FILES "${_video}"
	IP_TITLE "SATURN-FULLSET VIDEO"
)
saturn_add_sound_driver(video)
