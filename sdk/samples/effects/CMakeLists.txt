# Name:         CMakeLists.txt
# Description:  The effects sample (#1096): sounds kept as QOA in work RAM (saturn_add_asset) and in a RAM cartridge (a file
#               of the disc, saturn_qoa_file) play from a pool of sound RAM (codec/qoa_pool.h) over the music sample's song,
#               which comes from the disc. Its check is sdk/tests/effects_sample.py. sdk/CMakeLists.txt adds this folder only
#               when the 68k toolchain is there (saturn_m68k_found).
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_qoa_file(_music ../music/music.wav NAME MUSIC.QOA)
saturn_qoa_file(_blast blast.wav NAME BLAST.QOA)

saturn_add_disc(effects
	SOURCES main.c
	LIBRARIES codec
	FILES "${_music}" "${_blast}"
	IP_TITLE "SATURN-FULLSET EFFECTS"
)
saturn_add_sound_driver(effects)
foreach(_sound shot coin hit engine)
	saturn_add_asset(effects ${_sound}.wav FORMAT qoa)
endforeach()
