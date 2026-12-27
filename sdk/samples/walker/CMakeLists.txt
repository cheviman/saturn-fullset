# Name:         CMakeLists.txt
# Description:  A model animated by its points (#1047): satasset's mesh format makes one model of the eight COLLADA files
#               make_model.py wrote, a file a frame, and main.c walks it with libmic3d's render_between_xform. walker.py
#               checks the files are the script's and, on the emulator, the picture's command list against the points the
#               script gives the frame.
# Version:      0.2.0
# Created:      26-12-2026
# Modified:     26-12-2026 (0.2.0: its lists for the side it is seen from, #1048)
# Author:       Sebastian Toyos

saturn_add_disc(walker
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET WALKER"
)
set(_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _frames walk_${_frame}.dae)
endforeach()
# The faces' normals alone: the robot is lit flat.
saturn_add_asset(walker walk_0.dae FORMAT mesh FRAMES ${_frames} FRAME_NORMALS faces NAME walk
	VIEW walk.view FIXED)
