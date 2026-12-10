# Name:         CMakeLists.txt
# Description:  dram_cart_test (#29): Janus's RAM cartridge detection, dram-cart.c, built for the PC over a modelled
#               A-bus: the SCU's A-bus settings it writes (CS0's external wait on, so a cartridge that holds a read
#               with WAIT, as the SAROO does, gives its data and not the previous read's) and what it finds for a
#               1 MB cartridge, a 4 MB one and an ID that is neither.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/dram_cart -B build/dram_cart
#   cmake --build build/dram_cart --config Release
#   ctest --test-dir build/dram_cart -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(dram_cart_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds dram-cart.c and dram-cart.h. A cache variable so the same test measures another version of
# the detection without touching the tree: the control is 83546f08's, whose ASR0 had CS0's external wait off.
set(DRAM_CART_DIR "${LIBJANUS}/scu/bus/a/cs0/dram-cart" CACHE PATH "folder with the dram-cart.c the test builds")

add_executable(dram_cart_test
	dram_cart_test.c
	"${DRAM_CART_DIR}/dram-cart.c")
# host/ first: its scu/map.h sends MEMORY_READ and MEMORY_WRITE to the bus dram_cart_test.c models. ../mm/host gives
# the sys/cdefs.h every Janus header needs. dram-cart/map.h, the cartridge's own map, comes from LIBJANUS as it is.
target_include_directories(dram_cart_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${DRAM_CART_DIR}"
	"${LIBJANUS}/scu/bus/a/cs0/dram-cart"
	"${LIBJANUS}/scu/bus/a/cs0")
if(MSVC)
	target_compile_definitions(dram_cart_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(dram_cart_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(dram_cart_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	target_compile_options(dram_cart_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME dram_cart_test COMMAND dram_cart_test)
