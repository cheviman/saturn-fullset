# Name:         CMakeLists.txt
# Description:  The music sample (#17): music.wav (make_music.py) is encoded as QOA and put on the disc
#               (saturn_qoa_file), and plays from there, looped to the sample. Its check, sdk/tests/music_sample.py,
#               holds the sound against the file; the control disc's loop begins in the wrong place, and must
#               fail. The MAC control (#424) has a handler round the SMPC's straight in the BIOS's table, which doesn't keep
#               MACH and MACL for the decoder, and must fail too. music_voice plays voice.wav over it, on the stream's
#               second sound (#487). sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there
#               (saturn_m68k_found).
# Version:      0.2.0
# Created:      30-11-2026
# Modified:     22-12-2026 (0.2.0: music_voice, #487)
#               03-12-2026 (#424 the MAC control)
# Author:       Sebastian Toyos

saturn_qoa_file(_music music.wav NAME MUSIC.QOA)

foreach(_disc IN ITEMS music music_control music_mac_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES "${_music}"
		IP_TITLE "SATURN-FULLSET MUSIC"
	)
	saturn_add_sound_driver(${_disc})
endforeach()
target_compile_definitions(music_control PRIVATE MUSIC_CONTROL=1)
target_compile_definitions(music_mac_control PRIVATE MUSIC_MAC_CONTROL=1)

saturn_qoa_file(_voice voice.wav NAME VOICE.QOA)
saturn_add_disc(music_voice
	SOURCES main.c
	LIBRARIES codec
	FILES "${_music}" "${_voice}"
	IP_TITLE "SATURN-FULLSET MUSIC"
)
saturn_add_sound_driver(music_voice)
target_compile_definitions(music_voice PRIVATE MUSIC_VOICE=1)
