# Name:         CMakeLists.txt
# Description:  The 2D layer's test (#119): main.c draws scene.h, and layer2d.py checks the VDP1 command
#               list, the VDP2 registers, VRAM, colour RAM and the frame it leaves against what it works out
#               from scene.h. The three control discs build the same main.c with one thing changed, and
#               layer2d.py must fail on each, naming what moved; #120's: the depths of two overlapping sprites
#               swapped, two of equal depth added in the other order, a list one table longer than the
#               command table region (the layer's assert) and the control that one table fewer passes.
# Version:      0.3.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(layer2d
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET LAYER2D"
)

# The controls: LAYER2D_CONTROL picks what main.c changes (its values are in main.c), while scene.h, and so
# what layer2d.py expects, stays the same.
foreach(_control IN ITEMS "sprite_moved=1" "plane_scrolled=2" "priorities_swapped=3"
		"depths_swapped=4" "order_swapped=5" "overflow=6" "fill=7")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(layer2d_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET LAYER2D CONTROL"
	)
	target_compile_definitions(layer2d_${_control_name} PRIVATE LAYER2D_CONTROL=${_control_value})
endforeach()
