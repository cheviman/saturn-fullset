# Name:         CMakeLists.txt
# Description:  #85's test: satasset's mesh format converts house.obj, main.c draws it with libmic3d, and
#               model.py checks the command list it leaves in VDP1 VRAM, and its frame, against its own
#               projection of house.obj.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(model_house
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MODEL"
)
saturn_add_asset(model_house house.obj FORMAT mesh)
