# Name:         CMakeLists.txt
# Description:  The program's tables test (#1180): the same two windows drawn by a list the program writes itself
#               (draw_list_cmdts_hand), with the models copied into draw_list's (draw_list_cmdts_copy) and in called
#               runs (draw_list_cmdts_run); draw_list_cmdts.py checks the three pictures are the same. The control is
#               the run's program with the first model at another depth, over the polygon that is nearer than it, and
#               the script must fail on the picture.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

foreach(_way HAND COPY RUN CONTROL)
	string(TOLOWER "draw_list_cmdts_${_way}" _name)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DRAW LIST CMDTS ${_way}"
	)
	if(_way STREQUAL "CONTROL")
		target_compile_definitions(${_name} PRIVATE CMDTS_RUN CMDTS_CONTROL)
	else()
		target_compile_definitions(${_name} PRIVATE CMDTS_${_way})
	endif()
endforeach()
