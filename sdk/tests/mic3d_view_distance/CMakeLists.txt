# Name:         CMakeLists.txt
# Description:  The view distance (#1210): main.c, and mic3d_view_distance_step, the control, which links a copy of
#               libjanus's math3d.c that takes the sine table's entry below, as fix16_sincos does.
#               mic3d_view_distance.py runs and checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(mic3d_view_distance
	SOURCES main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET VIEW DISTANCE"
)

get_filename_component(_math_source "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus/gamemath/math3d.c" ABSOLUTE)
set(_weight "const int32_t weight = fov_angle & HALF_ANGLE_WEIGHT_MASK;")
file(READ "${_math_source}" _math)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_math_source}")
string(FIND "${_math}" "${_weight}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "mic3d_view_distance: ${_math_source} has no '${_weight}' to change")
endif()
string(REPLACE "${_weight}" "const int32_t weight = 0;" _math "${_math}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/math3d_step.c" CONTENT "${_math}" @ONLY NEWLINE_STYLE UNIX)
saturn_add_disc(mic3d_view_distance_step
	SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/math3d_step.c"
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET VIEW DISTANCE"
)
