# Name:         JanusConfig.cmake
# Description:  find_package(Janus) for an installed Janus: libjanus, saturn_add_disc and the host tools,
#               found from where this file sits; find_package(Janus COMPONENTS disc) for a host program, the
#               disc image's sources it compiles in (#918); find_package(Janus COMPONENTS host) for a game's logic
#               built and run on the PC (#27).
# Version:      0.4.0
# Created:      18-11-2026
# Modified:     27-12-2026 (0.4.0: disc_maker_add in the disc component and saturn_player_files, #1099);
#               21-12-2026 (0.3.0: the host component, #27; 0.2.0: SATURN_DISC_SOURCES and the disc component,
#               #918); 18-11-2026
# Author:       Sebastian Toyos

# Installed as <prefix>/share/janus/cmake/JanusConfig.cmake, in libyaul's install layout (its env.mk and
# make-ip): <prefix>/sh2eb-elf/lib and include for libjanus, <prefix>/share/janus/ip for ip.sx and its
# blobs, <prefix>/bin for the host tools. Nothing here holds a path written at install time, so the
# folder can be moved.
#
#   find_package(Janus REQUIRED)          # after project(), with Janus's sh2eb-elf.cmake as the toolchain
#   saturn_add_disc(mygame SOURCES main.c)
#
# A program of the PC, built with the PC's compiler, asks for the disc component alone: a game's disc maker, which
# makes the image saturn_add_disc's <name>_kit leaves for it (PLAYER_FILES, #918). It gets SATURN_DISC_SOURCES, the
# folder of satdisc_iso.c and satdisc_iso.h (MIT, tools/disc in the repository), and none of the Saturn's build:
#
#   find_package(Janus REQUIRED COMPONENTS disc)
#   add_executable(maker maker.c "${SATURN_DISC_SOURCES}/satdisc_iso.c")
#   target_include_directories(maker PRIVATE "${SATURN_DISC_SOURCES}")
#
# The same component gives disc_maker_add, the whole disc maker with its window (#1099; share/janus/maker/README.md).
#
# A game's logic built and run on the PC (#27) asks for the host component: saturn_add_host, saturn_host.cmake's:
#
#   find_package(Janus REQUIRED COMPONENTS host)
#   saturn_add_host(mygame_host SOURCES main.c LIBRARIES game2d)

include_guard(GLOBAL)

get_filename_component(_janus_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

# tools/CMakeLists.txt installs them there, with the host tools.
set(SATURN_DISC_SOURCES "${_janus_prefix}/share/janus/disc")
# The packing of a file for fs_load() (pack_file.h says which files a program compiles), for a game's own maker whose
# player's files include a packed one (#1101). disc_maker_add compiles them itself.
set(SATURN_PACK_SOURCES "${_janus_prefix}/share/janus/pack")

if(Janus_FIND_COMPONENTS)
	foreach(_janus_component IN LISTS Janus_FIND_COMPONENTS)
		if(NOT _janus_component MATCHES "^(disc|host)$")
			set(Janus_FOUND FALSE)
			set(Janus_NOT_FOUND_MESSAGE "Janus's components are disc (the disc image's sources for a host program) and "
				"host (a game's logic on the PC); '${_janus_component}' isn't one. A Saturn program asks for none.")
			return()
		endif()
	endforeach()
	if("disc" IN_LIST Janus_FIND_COMPONENTS)
		if(NOT EXISTS "${SATURN_DISC_SOURCES}/satdisc_iso.c" OR NOT EXISTS "${SATURN_DISC_SOURCES}/satdisc_iso.h")
			set(Janus_FOUND FALSE)
			set(Janus_NOT_FOUND_MESSAGE "no satdisc_iso.c and satdisc_iso.h in ${SATURN_DISC_SOURCES}: "
				"this Janus's host tools weren't installed (cmake --install <tools build> --prefix ${_janus_prefix})")
			return()
		endif()
		include("${_janus_prefix}/share/janus/maker/disc_maker.cmake")
		set(Janus_disc_FOUND TRUE)
	endif()
	if("host" IN_LIST Janus_FIND_COMPONENTS)
		if(CMAKE_SYSTEM_PROCESSOR STREQUAL "sh2")
			set(Janus_FOUND FALSE)
			set(Janus_NOT_FOUND_MESSAGE "the host component is built with the PC's compiler: configure without the "
				"Saturn's toolchain file")
			return()
		endif()
		set(SATURN_HOST_DIR "${_janus_prefix}/share/janus/host")
		set(SATURN_HOST_JANUS_DIR "${SATURN_HOST_DIR}/janus")
		if(NOT SATURN_HOST_TOOLS)
			set(SATURN_HOST_TOOLS "${_janus_prefix}/bin")
		endif()
		include("${CMAKE_CURRENT_LIST_DIR}/saturn_host.cmake")
		set(Janus_host_FOUND TRUE)
	endif()
	return()
endif()

if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "sh2" OR NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
	set(Janus_FOUND FALSE)
	set(Janus_NOT_FOUND_MESSAGE "Janus builds for the Saturn's SH-2: configure with its toolchain file, "
		"${CMAKE_CURRENT_LIST_DIR}/sh2eb-elf.cmake, and call find_package(Janus) after project(). "
		"A program of the PC asks for find_package(Janus COMPONENTS disc) or COMPONENTS host.")
	return()
endif()

set(SATURN_JANUS_STAGE "${_janus_prefix}/sh2eb-elf")
set(SATURN_IP_SX "${_janus_prefix}/share/janus/ip/ip.sx")
set(SATURN_IP_DIR "${_janus_prefix}/share/janus/ip")
if(NOT SATURN_HOST_TOOLS)
	set(SATURN_HOST_TOOLS "${_janus_prefix}/bin")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/saturn.cmake")
# saturn_player_files, the disc maker's list for the Saturn's build (#1099); it comes with the host tools' install.
include("${_janus_prefix}/share/janus/maker/player_files.cmake" OPTIONAL)
