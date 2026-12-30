# Name:         CMakeLists.txt
# Description:  The test of the cell cache (#1223, liblayer2d's cell_cache.h), judged by cell_cache.py: cells of 3 x 3
#               and 6 x 6 characters, at 320 and 640 dots, on one plane and two, and once in 256 colours. The controls build cell_cache.c into
#               the disc with a fault and must fail: take_shown gives away places on the screen, no_partial leaves out
#               the cells the view cuts.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

set(_cell_cache_lib ${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d)

foreach(_side IN ITEMS 3 6)
	foreach(_width IN ITEMS 320 640)
		foreach(_planes IN ITEMS 1 2)
			set(_name cell_cache_${_side}_${_width}_${_planes})
			saturn_add_disc(${_name}
				SOURCES main.c
				LIBRARIES layer2d
				IP_TITLE "SATURN-FULLSET CELL CACHE"
			)
			target_compile_definitions(${_name} PRIVATE
				CACHE_SIDE=${_side} CACHE_WIDTH=${_width} CACHE_PLANES=${_planes})
		endforeach()
	endforeach()
endforeach()

# 256 colours: the same pictures.
saturn_add_disc(cell_cache_3_320_2_256
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET CELL CACHE"
)
target_compile_definitions(cell_cache_3_320_2_256 PRIVATE CACHE_COLOURS=256)

foreach(_control IN ITEMS "take_shown=CELL_CACHE_CONTROL_TAKE_SHOWN" "no_partial=CELL_CACHE_CONTROL_NO_PARTIAL")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _define)
	foreach(_side IN ITEMS 3 6)
		set(_disc cell_cache_control_${_name}_${_side})
		saturn_add_disc(${_disc}
			SOURCES main.c ${_cell_cache_lib}/cell_cache.c
			LIBRARIES layer2d
			IP_TITLE "SATURN-FULLSET CELL CACHE"
		)
		target_include_directories(${_disc} PRIVATE ${_cell_cache_lib})
		target_compile_definitions(${_disc} PRIVATE CACHE_SIDE=${_side} ${_define})
	endforeach()
endforeach()
