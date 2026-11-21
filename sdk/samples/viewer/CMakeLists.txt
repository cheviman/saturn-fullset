# Name:         CMakeLists.txt
# Description:  The model viewer (#86): satasset's mesh format converts model.obj (with model.mtl and
#               model.png), main.c draws it with libmic3d and turns, moves and zooms it with the pad.
#               viewer.py checks, in htmlsaturn with the pad pressed by frame.mjs --input, the command list
#               it leaves in VDP1 VRAM and its frame against its own projection of model.obj; rebuild.py
#               checks that changing model.obj or model.png and building changes the disc.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(viewer
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET VIEWER"
)
saturn_add_asset(viewer model.obj FORMAT mesh)
