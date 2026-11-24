# Name:         CMakeLists.txt
# Description:  The stream sample (#175): long8.wav, a melody longer than a slot reaches (make_long.py), converted
#               by satasset (FORMAT pcm) and played looped by Janus's 68000 sound driver through the ring it streams
#               a long sample through. Its check, sdk/tests/stream_sample.py, plays it on the native emulator and
#               holds the audio against the WAV's samples read with Python's wave module; the control disc plays
#               the first part only, straight, and must fail. sdk/CMakeLists.txt adds this folder only when the
#               68k toolchain is there (saturn_m68k_found).
# Version:      0.1.0
# Created:      24-11-2026
# Modified:     24-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(stream
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET STREAM"
)
saturn_add_asset(stream long8.wav FORMAT pcm)
saturn_add_sound_driver(stream)

# The control: STREAM_CONTROL plays the sample's first part only, straight (main.c).
saturn_add_disc(stream_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET STREAM CONTROL"
)
saturn_add_asset(stream_control long8.wav FORMAT pcm)
saturn_add_sound_driver(stream_control)
target_compile_definitions(stream_control PRIVATE STREAM_CONTROL=1)
