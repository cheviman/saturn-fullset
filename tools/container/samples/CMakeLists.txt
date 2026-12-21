# Name:         CMakeLists.txt
# Description:  Every sample of sdk/samples built from an installed Janus, as a program outside the repository is, and
#               not from the tree's own build: what tools/container/samples.py builds in the container and outside
#               it (#30).
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(janus_samples LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)

file(GLOB _samples CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../../sdk/samples/*/CMakeLists.txt")
foreach(_file IN LISTS _samples)
	get_filename_component(_folder "${_file}" DIRECTORY)
	get_filename_component(_name "${_folder}" NAME)
	add_subdirectory("${_folder}" "${CMAKE_CURRENT_BINARY_DIR}/${_name}")
endforeach()
