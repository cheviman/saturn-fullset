# Name:         CMakeLists.txt
# Description:  Sounds with a place (#1242) in 3D: main.c moves three sounds round you and libmic3d draws each as a block.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(sound_place_sample
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET SOUND PLACE"
)
saturn_add_sound_driver(sound_place_sample)
foreach(_block listener engine siren drum post)
	saturn_add_asset(sound_place_sample ${_block}.obj FORMAT mesh)
endforeach()
