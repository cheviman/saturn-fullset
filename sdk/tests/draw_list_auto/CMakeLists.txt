# Name:         CMakeLists.txt
# Description:  The automatic interval's test (#1182): a list and a VDP2 setting a field, with about 80 % of it taken in
#               the CPU and in the VDP1, shown by draw_list_show (draw_list_auto_show) and, the control, by a program
#               that writes table 0's CMDLINK itself in the V blank of the registers
#               (draw_list_auto_control).
#               _fade and _fade_control are _show with a fade by mix as the back screen (#1186), in three places and two.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

foreach(_way SHOW CONTROL)
	string(TOLOWER "draw_list_auto_${_way}" _name)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DRAW LIST AUTO ${_way}"
	)
endforeach()
target_compile_definitions(draw_list_auto_show PRIVATE AUTO_SHOW)
target_compile_definitions(draw_list_auto_control PRIVATE AUTO_HAND)

# The fade by mix over the back screen (#1186), and its control, with two places of its three.
foreach(_way FADE FADE_CONTROL)
	string(TOLOWER "draw_list_auto_${_way}" _name)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET DRAW LIST AUTO ${_way}"
	)
endforeach()
target_compile_definitions(draw_list_auto_fade PRIVATE AUTO_FADE)
target_compile_definitions(draw_list_auto_fade_control PRIVATE AUTO_FADE_TWO)
