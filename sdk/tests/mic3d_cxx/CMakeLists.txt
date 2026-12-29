# Name:         CMakeLists.txt
# Description:  libmic3d from C and from C++ (#1151, scene.h): mic3d_cxx_c, mic3d_cxx_cpp, and the control,
#               mic3d_cxx_control, the C one with fewer depth cue levels. mic3d_cxx.py compares their VDP1 VRAM
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

function(cxx_disc name source)
	saturn_add_disc(${name}
		SOURCES ${source}
		LIBRARIES mic3d
		IP_TITLE "SATURN-FULLSET MIC3D CXX"
	)
	target_compile_definitions(${name} PRIVATE ${ARGN})
endfunction()

cxx_disc(mic3d_cxx_c main.c)
cxx_disc(mic3d_cxx_cpp main.cpp)
cxx_disc(mic3d_cxx_control main.c MIC3D_CXX_CONTROL=1)
