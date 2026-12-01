# Name:         CMakeLists.txt
# Description:  The music sample (#17): music.wav (make_music.py) is encoded as QOA and put on the disc
#               (saturn_qoa_file), and plays from there, looped to the sample. Its check, sdk/tests/music_sample.py,
#               holds the sound against the file; the control disc's loop begins in the wrong place, and must
#               fail. sdk/CMakeLists.txt adds this folder only when the 68k toolchain is there (saturn_m68k_found).
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

saturn_qoa_file(_music music.wav NAME MUSIC.QOA)

foreach(_disc IN ITEMS music music_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES "${_music}"
		IP_TITLE "SATURN-FULLSET MUSIC"
	)
	saturn_add_sound_driver(${_disc})
endforeach()
target_compile_definitions(music_control PRIVATE MUSIC_CONTROL=1)
