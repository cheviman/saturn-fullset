# Name:         CMakeLists.txt
# Description:  Janus's headers compiled as C++17 and C++20 by the SDK's own build (#1065): nothing is linked or run
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

foreach(_standard IN ITEMS 17 20)
	add_library(headers_cxx${_standard} OBJECT headers.cpp)
	set_target_properties(headers_cxx${_standard} PROPERTIES CXX_STANDARD ${_standard} CXX_STANDARD_REQUIRED ON)
	saturn_target_compile(headers_cxx${_standard})
endforeach()
