# Name:         CMakeLists.txt
# Description:  gamemath's C++ vec3 normalization pair test (#304): main.cxx runs fix16_vec3_t's
#               start_normalization and end_normalization on vectors of every length fix16 holds and prints the
#               results over the master's SCI; built twice: as the SDK leaves it, and the control, with the pair as
#               it was before #304. fix16_vec3_cxx.py builds this project from a reference build of the sdk, runs
#               both discs on the native emulator with --sci-out and checks the results against floating point.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(fix16_vec3_cxx LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(fix16_vec3_cxx
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET FIX16 VEC3 C++"
)

# The control: libyaul's pair, 1.0 / length() in fix16 (main.cxx), whose unit vectors fix16_vec3_cxx.py's checks
# must fail around 181, 1000 and 30000.
saturn_add_disc(fix16_vec3_cxx_control
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET FIX16 VEC3 C++ CONTROL"
)
target_compile_definitions(fix16_vec3_cxx_control PRIVATE FIX16_VEC3_CXX_CONTROL)
