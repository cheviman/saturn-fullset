# Name:         CMakeLists.txt
# Description:  The high-resolution sample (#417): libmic3d's textured scene at 704 x 224 with translucent boxes
#               over it, the VDP2's colour calculation blending them, one disc for each case of hires.h:
#               hires (translucent), hires_opaque (the control: the boxes' colour calculation off), hires_bare
#               (the scene alone), and at 352 x 224 hires_low (the boxes as VDP1 polygons with
#               half-transparency) and hires_low_bare. hires.py runs them, checks their frames against each other
#               and measures the load.
# Version:      0.2.0
# Created:      03-12-2026
# Modified:     24-12-2026 (0.2.0: hires_variable and hires_low_variable)
# Author:       Sebastian Toyos

foreach(_case IN ITEMS "hires 0" "hires_opaque 1" "hires_bare 2" "hires_low 3" "hires_low_bare 4")
	separate_arguments(_case)
	list(GET _case 0 _name)
	list(GET _case 1 _number)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES mic3d layer2d
		IP_TITLE "SATURN-FULLSET HIRES"
	)
	target_compile_definitions(${_name} PRIVATE HIRES_CASE=${_number})
endforeach()

# hires and hires_low with the frame buffers changed when the VDP1 has drawn the whole list, for a console: there the
# nearest polygons of the two flicker (21-12-2026). If they stop, a list was mixed with the next or cut by the change,
# and the frame rate these two hold is the VDP1's.
foreach(_case IN ITEMS "hires_variable 0" "hires_low_variable 3")
	separate_arguments(_case)
	list(GET _case 0 _name)
	list(GET _case 1 _number)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES mic3d layer2d
		IP_TITLE "SATURN-FULLSET HIRES VARIABLE"
	)
	target_compile_definitions(${_name} PRIVATE HIRES_CASE=${_number} HIRES_VARIABLE=1)
endforeach()
