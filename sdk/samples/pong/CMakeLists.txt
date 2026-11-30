# Name:         CMakeLists.txt
# Description:  The Pong sample (#46): a small complete game with a title, a match and its end, for one player
#               against the computer or for two, written with libgame2d alone. Its sounds are the pcm sample's.
#               sdk/tests/game2d/pong.py plays it. sdk/CMakeLists.txt adds this folder only when the 68k toolchain is
#               there (saturn_m68k_found), as the sound driver needs it.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(pong
	SOURCES main.c
	LIBRARIES game2d
	IP_TITLE "SATURN-FULLSET PONG"
)
saturn_add_asset(pong ../pcm/tone8.wav FORMAT pcm NAME tick)
saturn_add_asset(pong ../pcm/tone16.wav FORMAT pcm NAME point)
saturn_add_sound_driver(pong)
