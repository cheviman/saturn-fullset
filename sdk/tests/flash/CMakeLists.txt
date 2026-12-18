# Name:         CMakeLists.txt
# Description:  flash_test: Janus's flash ID getters (flash.h) built for the PC, to check that flash_vendor_get and
#               flash_device_get read the manufacturer's and the device's words from the Action Replay's two
#               AT29C010A, two different words (#892), no sooner than 10 ms after the ID entry, and return no
#               sooner than 10 ms after the exit (#897).
# Version:      0.2.0
# Created:      18-12-2026
# Modified:     18-12-2026 (0.2.0: the pauses, #897)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/flash -B build/flash
#   cmake --build build/flash --config Release
#   ctest --test-dir build/flash -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(flash_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds flash.h and flash/map.h. A cache variable so the same test measures another copy of the
# getters (libyaul's, the control) without touching the tree.
set(FLASH_DIR "${LIBJANUS}/scu/bus/a/cs0/flash" CACHE PATH "folder with the flash.h the test builds")

add_executable(flash_test flash_test.c)
# host/ first: its scu/map.h stands in for the SH-2's, sending MEMORY_READ and MEMORY_WRITE to the test's model
# of the two chips, and its cpu/frt.h gives the test's clock as the FRT. ../mm/host gives the sys/cdefs.h every
# Janus header needs. Janus's own scu/ and cpu/ folders are never on the path.
target_include_directories(flash_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${FLASH_DIR}")
if(MSVC)
	target_compile_definitions(flash_test PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(flash_test PRIVATE -U_FORTIFY_SOURCE -Wall -Wextra -pedantic -Werror)
endif()

enable_testing()
add_test(NAME flash_test COMMAND flash_test)
