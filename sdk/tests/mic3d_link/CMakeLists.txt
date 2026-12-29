# Name:         CMakeLists.txt
# Description:  Faces drawn in the sort's order whatever their attribute's link_type says (#1174, main.c): mic3d_link
#               leaves it at 0, mic3d_link_assign sets the assign, which must give the same list, and mic3d_link_skip
#               sets a skip in one face, which must then not be drawn. mic3d_link.py runs and checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

# main.c's LINK_MODE
set(_link_mic3d_link 0)
set(_link_mic3d_link_assign 1)
set(_link_mic3d_link_skip 2)

foreach(_disc IN ITEMS mic3d_link mic3d_link_assign mic3d_link_skip)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D LINK"
	)
	target_compile_definitions(${_disc} PRIVATE LINK_MODE=${_link_${_disc}})
endforeach()
