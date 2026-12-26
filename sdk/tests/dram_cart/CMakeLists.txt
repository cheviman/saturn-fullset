# Name:         CMakeLists.txt
# Description:  dram_cart_test (#29): Janus's RAM cartridge detection, dram-cart.c, built for the PC over a modelled
#               A-bus: the SCU's A-bus settings it writes (CS0's external wait on, so a cartridge that holds a read
#               with WAIT, as the SAROO does, gives its data and not the previous read's) and what it finds for a
#               1 MB cartridge, a 4 MB one and an ID that is neither. Then the SAROO's 8 MB beside it (#1062):
#               saroo_ram_test finds them, or not, over the same kind of bus, and dram_cart_heap_test has them in the
#               cartridge's heap, over the PC's memory.
# Version:      0.2.0
# Created:      08-12-2026
# Modified:     26-12-2026 (0.2.0: the SAROO's 8 MB, #1062); 08-12-2026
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
# the detection without touching the tree: the control is 904837ad's, whose ASR0 had CS0's external wait off.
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

# The SAROO's 8 MB. A cache variable, as DRAM_CART_DIR: the controls are copies that skip a check.
set(SAROO_DIR "${LIBJANUS}/scu/bus/a/cs2/saroo")
set(SAROO_RAM_SOURCE "${SAROO_DIR}/saroo_ram.c" CACHE FILEPATH "the saroo_ram.c the test builds")
add_executable(saroo_ram_test
	saroo_ram_test.c
	"${SAROO_RAM_SOURCE}")
target_include_directories(saroo_ram_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${SAROO_DIR}"
	"${LIBJANUS}/scu/bus/a/cs0/dram-cart")

# The heap as it is, with TLSF. NDEBUG: the "late" case asks what a release build answers past the assert.
add_executable(dram_cart_heap_test
	dram_cart_heap_test.c
	"${LIBJANUS}/kernel/mm/dram_cart_heap.c"
	"${LIBJANUS}/kernel/mm/dram_cart_heap_saroo.c"
	"${LIBJANUS}/kernel/mm/tlsf.c")
target_include_directories(dram_cart_heap_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${SAROO_DIR}"
	"${LIBJANUS}/scu/bus/a/cs0/dram-cart"
	"${LIBJANUS}/kernel")
target_compile_definitions(dram_cart_heap_test PRIVATE NDEBUG)

foreach(_test IN ITEMS dram_cart_test saroo_ram_test dram_cart_heap_test)
	if(MSVC)
		target_compile_definitions(${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
		set_source_files_properties(${_test}.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
	else()
		set_source_files_properties(${_test}.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
		target_compile_options(${_test} PRIVATE -U_FORTIFY_SOURCE)
	endif()
endforeach()

enable_testing()
add_test(NAME dram_cart_test COMMAND dram_cart_test)
add_test(NAME saroo_ram_test COMMAND saroo_ram_test)
foreach(_case IN ITEMS saroo4 saroo1 saroo0 none4 none0 unasked late)
	add_test(NAME dram_cart_heap_${_case} COMMAND dram_cart_heap_test ${_case})
endforeach()
