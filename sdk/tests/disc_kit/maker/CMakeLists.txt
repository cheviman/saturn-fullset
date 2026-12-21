# Name:         CMakeLists.txt
# Description:  sdk/tests/disc_kit's maker (#918): a program of the PC, built with the PC's compiler, that compiles in
#               the disc image's sources an installed Janus gives (find_package(Janus COMPONENTS disc)), as a game's
#               disc maker does (sdk/README.md).
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/disc_kit/maker -B <build> -DJanus_DIR=<prefix>/share/janus/cmake
#   cmake --build <build> --config Release

cmake_minimum_required(VERSION 3.21)
project(disc_kit_maker LANGUAGES C)

find_package(Janus REQUIRED COMPONENTS disc)

add_executable(disc_kit_maker maker.c "${SATURN_DISC_SOURCES}/satdisc_iso.c")
target_include_directories(disc_kit_maker PRIVATE "${SATURN_DISC_SOURCES}")
set_target_properties(disc_kit_maker PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
# The sources build with no warning on the three systems' compilers (tools/CMakeLists.txt's options); here a warning
# stops the test, so the installed sources are held to it.
if(MSVC)
	target_compile_options(disc_kit_maker PRIVATE /W4 /WX /utf-8)
	target_compile_definitions(disc_kit_maker PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_options(disc_kit_maker PRIVATE -Wall -Wextra -pedantic -Werror)
endif()
