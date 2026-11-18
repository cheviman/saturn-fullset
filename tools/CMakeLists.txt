# Name:         CMakeLists.txt
# Description:  The host tools the SDK's build runs on the PC: satdisc (the disc image and its cue) and
#               janus (the SDK's command line).
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

# Built with the PC's own compiler, apart from the Saturn build (CMake takes one toolchain per
# build tree):
#   cmake -S tools -B build/tools
#   cmake --build build/tools --config Release

cmake_minimum_required(VERSION 3.21)
project(saturn_tools LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# One folder for every configuration, so the SDK finds the tools in the same place with
# single-config (Ninja, make) and multi-config (Visual Studio) generators.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
foreach(_config IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_config} "${CMAKE_BINARY_DIR}")
endforeach()

if(MSVC)
	add_compile_options(/W4 /utf-8)
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
	add_compile_options(-Wall -Wextra -pedantic)
endif()

add_executable(satdisc disc/satdisc.c)

add_executable(janus janus/janus.c)
if(WIN32)
	# CommandLineToArgvW: the arguments in UTF-16, since argv is in the ANSI code page (janus.c).
	target_link_libraries(janus PRIVATE shell32)
endif()

# Into bin/ of the folder the SDK installs into (sdk/CMakeLists.txt), after the build:
#   cmake --install build/tools --config Release --prefix <folder>
install(TARGETS satdisc janus RUNTIME DESTINATION bin)
