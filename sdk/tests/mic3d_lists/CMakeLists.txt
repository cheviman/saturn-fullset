# Name:         CMakeLists.txt
# Description:  libmic3d's two lists' discs (#1142): main.c draws lists.h's frames with one list and with two, held at
#               two different frames so that both places are read, and the discs that must stop on an assert.
#               mic3d_lists.py runs and checks them.
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS one two split unlit)
	string(TOUPPER ${_disc} _DISC)
	foreach(_frames IN ITEMS 30 31)
		saturn_add_disc(mic3d_lists_${_disc}${_frames}
			SOURCES main.c
			LIBRARIES mic3d
			IP_TITLE "SATURN-FULLSET MIC3D LISTS"
		)
		target_compile_definitions(mic3d_lists_${_disc}${_frames} PRIVATE
			"ML_DISC=ML_DISC_${_DISC}" "ML_FRAMES_COUNT=${_frames}")
	endforeach()
endforeach()

foreach(_disc IN ITEMS long auto double)
	string(TOUPPER ${_disc} _DISC)
	saturn_add_disc(mic3d_lists_${_disc}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D LISTS"
	)
	target_compile_definitions(mic3d_lists_${_disc} PRIVATE "ML_DISC=ML_DISC_${_DISC}")
endforeach()
