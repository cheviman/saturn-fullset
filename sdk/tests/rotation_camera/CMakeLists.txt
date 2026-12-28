# Name:         CMakeLists.txt
# Description:  A floor and a ceiling from a camera's matrix (#1108): main.c draws scene.h's planes with
#               rotation_camera_set and its walls with libmic3d, and camera.py checks the frame against a ray cast of
#               its own; rotation_camera_wide has both surfaces in planes of 2 x 1 pages. The controls: the floor
#               of the version before (rotation_floor_set, a level camera in 1,024 steps), and the tables written at
#               once instead of put with the frame; camera.py must fail on both.
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(rotation_camera
	SOURCES main.c
	LIBRARIES layer2d mic3d
	IP_TITLE "SATURN-FULLSET CAMERA"
)

saturn_add_disc(rotation_camera_wide
	SOURCES main.c
	LIBRARIES layer2d mic3d
	IP_TITLE "SATURN-FULLSET CAMERA WIDE"
)
target_compile_definitions(rotation_camera_wide PRIVATE ROTATION_CAMERA_WIDE=1)

foreach(_control IN ITEMS "old_floor=1" "at_once=2")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(rotation_camera_control_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d mic3d
		IP_TITLE "SATURN-FULLSET CAMERA CONTROL"
	)
	target_compile_definitions(rotation_camera_control_${_control_name} PRIVATE ROTATION_CAMERA_CONTROL=${_control_value})
endforeach()
