# Name:         CMakeLists.txt
# Description:  The two-console Pong (#47): two Saturns joined by the link cable play a match with rollback, one player
#               each. Its rules are match.c, which sdk/tests/rollback plays on the PC too. Its sounds are the pcm sample's.
#               sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there, as pong's.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(net_pong
	SOURCES main.c match.c
	LIBRARIES game2d net
	IP_TITLE "SATURN-FULLSET NET PONG"
)
saturn_add_asset(net_pong ../pcm/tone8.wav FORMAT pcm NAME tick)
saturn_add_asset(net_pong ../pcm/tone16.wav FORMAT pcm NAME point)
saturn_add_sound_driver(net_pong)

# For tests/net_disc.py: the same with its players' buttons from a script, which says what it came to and stops.
saturn_add_disc(net_pong_script
	SOURCES main.c match.c
	LIBRARIES game2d net
	IP_TITLE "SATURN-FULLSET NET PONG S"
)
saturn_add_asset(net_pong_script ../pcm/tone8.wav FORMAT pcm NAME tick)
saturn_add_asset(net_pong_script ../pcm/tone16.wav FORMAT pcm NAME point)
saturn_add_sound_driver(net_pong_script)
target_compile_definitions(net_pong_script PRIVATE NET_PONG_SCRIPT)
