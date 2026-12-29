# Name:         CMakeLists.txt
# Description:  The test of the screens a program writes (#1146, liblayer2d's page_plane.h): page_planes is checked by
#               page_planes.py picture by picture; page_planes_control_shown writes a scene into the copy on the screen
#               and must show a mix; page_planes_control_map gives a two-page plane an odd page and must stop on the
#               layer's assert; page_planes_one_copy and page_planes_nbg1_alone run the same frames with one copy and with
#               one screen.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS "page_planes=0" "page_planes_control_shown=1" "page_planes_control_map=2"
		"page_planes_one_copy=3" "page_planes_nbg1_alone=4")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _control)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET PAGE PLANES"
	)
	target_compile_definitions(${_name} PRIVATE PAGE_PLANES_CONTROL=${_control})
endforeach()
