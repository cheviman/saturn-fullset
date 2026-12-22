# Name:         CMakeLists.txt
# Description:  vdp2_test: Janus's VDP2 scroll screen setters (vdp2_scrn_cell.c, vdp2_scrn_bitmap.c)
#               built for the PC, to compare the VDP2 registers a screen set as bitmap and then as
#               cells is left with against the same screen set as cells from the start (#78), and
#               vdp2_vram.c, to read back the VRAM control vdp2_vram_control_set keeps (#187), and
#               vdp2_scrn_cc.c, the colour calculation setters' bits (#69), and vdp2_scrn_rotation.c's
#               screen-over pattern name setter (#571), and vdp2_scrn_fields.c, a screen's fields from the
#               manual's values (#613), and vdp2_cram.c, the colour RAM mode's setter (#760), and
#               vdp2_scrn_sf.c, a screen's special function (#939).
# Version:      0.7.0
# Created:      20-11-2026
# Modified:     08-12-2026 (0.4.0: vdp2_scrn_rotation_over_pattern_set, #571)
#               09-12-2026 (0.5.0: vdp2_scrn_fields.c and the calls by field and by byte number, #613)
#               14-12-2026 (0.6.0: vdp2_cram.c built, its mode setter checked when cram.h names the modes, #760)
#               21-12-2026 (0.7.0: vdp2_scrn_sf.c built, #939)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/vdp2 -B build/vdp2
#   cmake --build build/vdp2 --config Release
#   ctest --test-dir build/vdp2 -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(vdp2_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds vdp2_scrn_cell.c, vdp2_scrn_bitmap.c and the vdp2/ headers. A cache variable so
# the same test measures another copy of the setters (libyaul's) without touching the tree.
set(VDP_DIR "${LIBJANUS}/scu/bus/b/vdp" CACHE PATH "folder with the vdp2_scrn_cell.c the test builds")

# The setters include "vdp-internal.h" in quotes, which the compiler looks for first beside the source
# file, where Janus's real one sits and brings in VDP1, the SCU's DMA and the SH-2's headers. Built
# from a byte-for-byte copy in the build folder, they find host/vdp-internal.h instead. configure_file
# copies again whenever the source changes.
set(MEASURED_SOURCES "")
foreach(source vdp2_scrn_cell.c vdp2_scrn_bitmap.c vdp2_scrn_sf.c vdp2_vram.c vdp2_cram.c)
	configure_file("${VDP_DIR}/${source}" "${CMAKE_CURRENT_BINARY_DIR}/measured/${source}" COPYONLY)
	list(APPEND MEASURED_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/measured/${source}")
endforeach()
# The colour calculation setters (#69) are Janus's alone: a copy without them (libyaul's) is measured without
# their checks, which the test says it skipped.
set(VDP2_TEST_CC OFF)
if(EXISTS "${VDP_DIR}/vdp2_scrn_cc.c")
	set(VDP2_TEST_CC ON)
	configure_file("${VDP_DIR}/vdp2_scrn_cc.c" "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_cc.c" COPYONLY)
	list(APPEND MEASURED_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_cc.c")
endif()

# The screen-over pattern name setter (#571) is Janus's alone, as the colour calculation's: a copy of
# vdp2_scrn_rotation.c without it (libyaul's) is measured without its checks, which the test says it skipped.
set(VDP2_TEST_OVPNR OFF)
file(READ "${VDP_DIR}/vdp2_scrn_rotation.c" _rotation_source)
string(FIND "${_rotation_source}" "vdp2_scrn_rotation_over_pattern_set" _ovpnr_at)
if(NOT _ovpnr_at EQUAL -1)
	set(VDP2_TEST_OVPNR ON)
	configure_file("${VDP_DIR}/vdp2_scrn_rotation.c" "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_rotation.c"
		COPYONLY)
	list(APPEND MEASURED_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_rotation.c")
endif()

# The register-level calls and the tables written to VRAM (#581) are Janus's alone too: a copy without them is
# measured without their checks, which the test says it skipped.
set(VDP2_TEST_REGS OFF)
file(READ "${VDP_DIR}/vdp2_regs.c" _regs_source)
string(FIND "${_regs_source}" "vdp2_regs_bits_set" _regs_at)
if(NOT _regs_at EQUAL -1 AND EXISTS "${VDP_DIR}/vdp2_vram_tables.c")
	set(VDP2_TEST_REGS ON)
	foreach(source vdp2_regs.c vdp2_vram_tables.c)
		configure_file("${VDP_DIR}/${source}" "${CMAKE_CURRENT_BINARY_DIR}/measured/${source}" COPYONLY)
		list(APPEND MEASURED_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/measured/${source}")
	endforeach()
endif()

# A scroll screen's fields from the manual's values and the register-level calls by field and by byte number (#613)
# are Janus's alone too: a copy without vdp2_scrn_fields.c is measured without their checks, which the test says it
# skipped.
set(VDP2_TEST_FIELDS OFF)
if(VDP2_TEST_REGS AND EXISTS "${VDP_DIR}/vdp2_scrn_fields.c")
	set(VDP2_TEST_FIELDS ON)
	configure_file("${VDP_DIR}/vdp2_scrn_fields.c" "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_fields.c" COPYONLY)
	list(APPEND MEASURED_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/measured/vdp2_scrn_fields.c")
endif()

# The colour RAM modes' names (#760) are Janus's alone too: a copy whose vdp2/cram.h names none (libyaul's) is measured
# without the mode checks, which the test says it skipped.
set(VDP2_TEST_CRAM OFF)
file(READ "${VDP_DIR}/vdp2/cram.h" _cram_header)
string(FIND "${_cram_header}" "#define VDP2_CRAM_MODE_2 " _cram_modes_at)
if(NOT _cram_modes_at EQUAL -1)
	set(VDP2_TEST_CRAM ON)
endif()

add_executable(vdp2_test vdp2_test.c ${MEASURED_SOURCES})
if(VDP2_TEST_CRAM)
	target_compile_definitions(vdp2_test PRIVATE VDP2_TEST_CRAM=1)
endif()
if(VDP2_TEST_REGS)
	target_compile_definitions(vdp2_test PRIVATE VDP2_TEST_REGS=1)
endif()
if(VDP2_TEST_CC)
	target_compile_definitions(vdp2_test PRIVATE VDP2_TEST_CC=1)
endif()
if(VDP2_TEST_OVPNR)
	target_compile_definitions(vdp2_test PRIVATE VDP2_TEST_OVPNR=1)
endif()
if(VDP2_TEST_FIELDS)
	target_compile_definitions(vdp2_test PRIVATE VDP2_TEST_FIELDS=1)
endif()
# host/ first: its vdp-internal.h and gamemath/fix16*.h stand in for the SH-2 ones, and its assert.h
# leaves out the Saturn size checks. ../mm/host gives the sys/cdefs.h every Janus header needs. Janus's
# libc folder is never on the path, so stdio.h, stdlib.h and string.h are the host's.
target_include_directories(vdp2_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${VDP_DIR}"
	"${LIBJANUS}/gamemath")
if(MSVC)
	target_compile_definitions(vdp2_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(vdp2_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(vdp2_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(vdp2_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME vdp2_test COMMAND vdp2_test)
