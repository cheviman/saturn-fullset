# Name:         CMakeLists.txt
# Description:  render_clear_end_set's discs (#1177): main.c with the clear polygon as it comes, ended at a row in the
#               middle and left out, each with one list and with two. mic3d_clear.py runs and checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

# main.c's CLEAR_END: none for no call, a row under the erase's last at 320x224, and one that the erase reaches
set(_end_whole "")
set(_end_ended CLEAR_END=200)
set(_end_out CLEAR_END=100)

foreach(_disc IN ITEMS whole ended out)
	foreach(_lists IN ITEMS 1 2)
		saturn_add_disc(mic3d_clear_${_disc}${_lists}
			SOURCES main.c
			LIBRARIES mic3d
			IP_TITLE "SATURN-FULLSET MIC3D CLEAR"
		)
		target_compile_definitions(mic3d_clear_${_disc}${_lists} PRIVATE CLEAR_LISTS=${_lists} ${_end_${_disc}})
	endforeach()
endforeach()
