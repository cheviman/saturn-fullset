# Name:         CMakeLists.txt
# Description:  The called runs' test (#1181): a bones_scene_t of the two SH-2s, runs of several arrays and runs cut in
#               parts, drawn by a list the program writes itself (draw_list_run_arrays_hand) and by draw_list's called
#               runs (draw_list_run_arrays_run); draw_list_run_arrays.py checks the two pictures are the same. The
#               control is the run's program with the polygon that goes through a model drawn over it, and the script
#               must fail on the picture.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

foreach(_way HAND RUN CONTROL)
	string(TOLOWER "draw_list_run_arrays_${_way}" _name)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d mic3d
		IP_TITLE "SATURN-FULLSET RUN ARRAYS ${_way}"
	)
	if(_way STREQUAL "CONTROL")
		target_compile_definitions(${_name} PRIVATE ARRAYS_RUN ARRAYS_CONTROL)
	else()
		target_compile_definitions(${_name} PRIVATE ARRAYS_${_way})
	endif()
endforeach()
