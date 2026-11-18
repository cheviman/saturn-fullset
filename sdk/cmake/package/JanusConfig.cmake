# Name:         JanusConfig.cmake
# Description:  find_package(Janus) for an installed Janus: libjanus, saturn_add_disc and the host tools,
#               found from where this file sits.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

# Installed as <prefix>/share/janus/cmake/JanusConfig.cmake, in libyaul's install layout (its env.mk and
# make-ip): <prefix>/sh2eb-elf/lib and include for libjanus, <prefix>/share/janus/ip for ip.sx and its
# blobs, <prefix>/bin for the host tools. Nothing here holds a path written at install time, so the
# folder can be moved.
#
#   find_package(Janus REQUIRED)          # after project(), with Janus's sh2eb-elf.cmake as the toolchain
#   saturn_add_disc(mygame SOURCES main.c)

include_guard(GLOBAL)

if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "sh2" OR NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
	set(Janus_FOUND FALSE)
	set(Janus_NOT_FOUND_MESSAGE "Janus builds for the Saturn's SH-2: configure with its toolchain file, "
		"${CMAKE_CURRENT_LIST_DIR}/sh2eb-elf.cmake, and call find_package(Janus) after project()")
	return()
endif()

get_filename_component(_janus_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

set(SATURN_JANUS_STAGE "${_janus_prefix}/sh2eb-elf")
set(SATURN_IP_SX "${_janus_prefix}/share/janus/ip/ip.sx")
set(SATURN_IP_DIR "${_janus_prefix}/share/janus/ip")
if(NOT SATURN_HOST_TOOLS)
	set(SATURN_HOST_TOOLS "${_janus_prefix}/bin")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/saturn.cmake")
