# Name:         CMakeLists.txt
# Description:  The discs that measure two of the samples' models (#1048, #1050), as saturn_add_model_cost makes one of a
#               game's: the walker, animated and with its lists for the side it is seen from, and the viewer's model.
#               sdk/tests/model_cost.py reads them on the emulator beside satasset's own estimate.
#               The fit_ ones are what that estimate of an SH-2's time is taken from (model_cost.py --fit): faces that share
#               their points and faces that don't, animated and still, lit and not. The others aren't in it: they say how far
#               it is from a model it hasn't seen.
# Version:      0.2.0
# Created:      26-12-2026
# Modified:     27-12-2026 (0.2.0: the discs the estimate of the master SH-2 is taken from, #1050)
# Author:       Sebastian Toyos

set(_walker "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/walker")
set(_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _frames "${_walker}/walk_${_frame}.dae")
endforeach()
saturn_add_model_cost(cost_walker "${_walker}/walk_0.dae" FRAMES ${_frames} FRAME_NORMALS faces VIEW "${_walker}/walk.view" FIXED)

set(_viewer "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/viewer")
saturn_add_model_cost(cost_viewer "${_viewer}/model.obj" VIEW viewer.view)

saturn_add_model_cost(cost_ball ../mic3d/point_ball.obj VIEW fit_unlit.view)
saturn_add_model_cost(cost_room ../mic3d/lamps_room.obj VIEW fit.view FIXED)

foreach(_model IN ITEMS sheet loose)
	saturn_add_model_cost(cost_fit_${_model} ${_model}_0.obj FRAMES ${_model}_1.obj ${_model}_2.obj ${_model}_3.obj
		FRAME_NORMALS faces VIEW fit.view FIXED)
	saturn_add_model_cost(cost_fit_${_model}_still ${_model}_0.obj OPTIMIZE none VIEW fit_unlit.view)
	saturn_add_model_cost(cost_fit_${_model}_half ${_model}_2.obj OPTIMIZE none VIEW fit_unlit.view)
endforeach()
# Its faces merged: a small model, which says what drawing one takes at all.
saturn_add_model_cost(cost_fit_small sheet_0.obj VIEW fit.view FIXED)
saturn_add_model_cost(cost_fit_cask ../mic3d/reduce_cask.obj VIEW fit.view FIXED)
