# Name:         CMakeLists.txt
# Description:  The model editor's reference (#1049): libmic3d drawing the scenes of scenes.h, which model_editor.py holds
#               satmodel's pictures against. The conversions here and the ones model_editor.py asks satmodel for are the same.
# Version:      0.1.0
# Created:      26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(model_editor
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MODEL EDITOR"
)
saturn_add_asset(model_editor ../../samples/viewer/model.obj FORMAT mesh NAME viewer)
saturn_add_asset(model_editor ../mic3d/texture_colors.obj FORMAT mesh COLORS 16 COLORS_MATERIAL window 256 NAME colors)
saturn_add_asset(model_editor ../mic3d/baked_lamps.obj FORMAT mesh LAMPS ../mic3d/baked_lamps.txt NAME room)
set(_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _frames ../../samples/walker/walk_${_frame}.dae)
endforeach()
saturn_add_asset(model_editor ../../samples/walker/walk_0.dae FORMAT mesh FRAMES ${_frames} NAME walk)
