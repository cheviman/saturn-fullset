# Name:         CMakeLists.txt
# Description:  The discs that measure two of the samples' models (#1048, #1050), as saturn_add_model_cost makes one of a
#               game's: the walker, animated and with its lists for the side it is seen from, and the viewer's model.
#               sdk/tests/model_cost.py reads them on the emulator beside satasset's own estimate.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

set(_walker "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/walker")
set(_frames "")
foreach(_frame RANGE 1 7)
	list(APPEND _frames "${_walker}/walk_${_frame}.dae")
endforeach()
saturn_add_model_cost(cost_walker "${_walker}/walk_0.dae" FRAMES ${_frames} FRAME_NORMALS faces VIEW "${_walker}/walk.view" FIXED)

set(_viewer "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/viewer")
saturn_add_model_cost(cost_viewer "${_viewer}/model.obj" VIEW viewer.view)
