# Name:         CMakeLists.txt
# Description:  #85's test: satasset's mesh format converts house.obj, main.c draws it with libmic3d, and
#               model.py checks the command list it leaves in VDP1 VRAM, and its frame, against its own
#               projection of house.obj.
# Version:      0.3.0
# Created:      21-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(model_house
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MODEL"
)
saturn_add_asset(model_house house.obj FORMAT mesh)

# #140's test: the same program draws house_textured.obj, whose walls and sides take characters from
# house_textured.png; NAME house keeps main.c's symbol.
saturn_add_disc(model_house_textured
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MODEL TEXTURED"
)
saturn_add_asset(model_house_textured house_textured.obj FORMAT mesh NAME house)

# #141's test: the same program draws house_tri.glb, a glTF 2.0 model of the house in triangles
# (house_gltf.py writes it from house_tri.obj); NAME house keeps main.c's symbol.
saturn_add_disc(model_house_gltf
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MODEL GLTF"
)
saturn_add_asset(model_house_gltf house_tri.glb FORMAT mesh NAME house)
