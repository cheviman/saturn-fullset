# Name:         CMakeLists.txt
# Description:  smpc_test: Janus's SMPC peripheral parser built for the PC and fed INTBACK results batch by
#               batch through its own interrupt handler, to check the peripheral list it builds behind a
#               multitap (#77) against a pad straight on the port, and the device getters on a port with
#               something on it and on one with nothing (#461), and each pad's held and released behind a
#               multitap across INTBACKs, from its own connector's previous bytes (#467), and a 3D pad's axes
#               after it switches from digital mode to analog (#557), and the collection each VBLANK-IN leaves
#               for smpc_peripheral_steady_set (#998), and the IDs of what each port has directly on it (#1071).
# Version:      0.6.0
# Created:      20-11-2026
# Modified:     26-12-2026 (0.6.0: what is directly on each port, #1071)
#               23-12-2026 (0.5.0: the steady way, #998)
#               13-12-2026 (0.4.0: the 3D pad's mode switch, #557)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/smpc -B build/smpc
#   cmake --build build/smpc --config Release
#   ctest --test-dir build/smpc -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(smpc_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds smpc_peripheral.c, smpc-internal.h and smpc/peripheral.h. A cache variable so the
# same test measures another version of the parser (libyaul's, for #77) without touching the tree; the
# SMPC's register map, commands and RTC still come from LIBJANUS.
set(SMPC_DIR "${LIBJANUS}/scu/bus/cpu/smpc" CACHE PATH "folder with the smpc_peripheral.c the test builds")
# libyaul inverted every data byte as it parsed it; Janus keeps them as the SMPC sends them (#36). 0xFF
# when SMPC_DIR is libyaul's parser, so the test compares the same bytes.
set(TEST_DATA_XOR "0x00" CACHE STRING "XOR the parser applies to every data byte")
# The getters (smpc_peripherals.c beside the parser) are checked against ST-169's data formats (#461). OFF
# for a parser whose getters read the bytes another way, such as libyaul's, which inverted them as it parsed.
option(TEST_GETTERS "check the *_get and *_port getters of SMPC_DIR's smpc_peripherals.c" ON)

add_executable(smpc_test
	smpc_test.c
	"${SMPC_DIR}/smpc_peripheral.c"
	"${LIBJANUS}/kernel/mm/memb.c")
if(TEST_GETTERS)
	target_sources(smpc_test PRIVATE "${SMPC_DIR}/smpc_peripherals.c")
	target_compile_definitions(smpc_test PRIVATE TEST_GETTERS=1)
else()
	target_compile_definitions(smpc_test PRIVATE TEST_GETTERS=0)
endif()
# host/ first: its scu/map.h puts the SMPC's registers in an array the test owns, and its scu/ic.h hands
# the test the interrupt handler smpc_peripheral_init() installs. ../mm/host gives memb.c its internal.h
# and the sys/cdefs.h every Janus header needs. Janus's libc folder is never on the path, so assert.h,
# stdlib.h and string.h are the host's.
target_include_directories(smpc_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${SMPC_DIR}"
	"${LIBJANUS}/scu/bus/cpu/smpc"
	"${LIBJANUS}/kernel"
	"${LIBJANUS}/kernel/mm"
	"${LIBJANUS}/gamemath")
target_compile_definitions(smpc_test PRIVATE "TEST_DATA_XOR=${TEST_DATA_XOR}")
if(MSVC)
	target_compile_definitions(smpc_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(smpc_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(smpc_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(smpc_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME smpc_test COMMAND smpc_test)
