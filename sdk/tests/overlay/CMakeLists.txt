# Name:         CMakeLists.txt
# Description:  sdk/tests/overlay.py's project (#905): a disc whose resident code loads three overlays in turn, their
#               region in low work RAM, the same disc with the region in high work RAM, the same program loading them
#               in the background while it counts its frames, with a big one too (#908), and two programs that must not
#               link: an overlay bigger than its region (and the same overlay in a region it fits, its control) and an
#               overlay that calls another. And in C++ (#1058): a disc whose resident code and two overlays share what
#               C++ shares, an overlay in C++ of a program in C, and three like it whose static objects must stop the
#               build. And with several regions (#1119): a disc with two in high work RAM and one in low, its control,
#               and the cross reference within a region and between two. And libraries in the overlays (#1155): a disc
#               whose two overlays and program each have libmic3d, its control, and two programs for the resident size. And
#               overlays of C or C++ and assembly (#1167). And libjanus's gamemath in the overlays (#1172): a disc that
#               draws with it there, its reference, one whose resident code needs it too, and one with two overlays that do. And the
# slave's cache purged by the load (#1201), and its control. And an overlay that includes the headers of its program's
# assets (#1217), and headers of the project's own (#1232). And overlays that define what runs before a load, which must not link (#1218),
# or C++'s operator new or delete (#1219).
# Version:      0.13.0
# Created:      21-12-2026
# Modified:     30-12-2026 (0.12.0: the project's own headers, #1232); 29-12-2026 (0.11.0: C++'s operator new and delete, #1219); 29-12-2026 (0.10.0: what an overlay can't define, #1218); 29-12-2026 (0.9.0: the headers of the program's assets, #1217); 29-12-2026 (0.8.0: the slave's purge, #1201); 29-12-2026 (0.7.0: gamemath in the overlays, #1172); 29-12-2026 (0.6.0: C or C++ and assembly, #1167); 29-12-2026 (0.5.0: a library in the overlays, #1155); 28-12-2026 (0.4.0: several regions, #1119); 26-12-2026 (0.3.0: overlays in C++, #1058); 21-12-2026 (0.2.0: overlay_background, #908); 21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/lwram_sections is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/overlay -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# overlay.py builds overlay_bytes_disc, overlay_bytes_control_disc, overlay_disc, overlay_high_disc, overlay_background_disc, overlay_cxx_disc, overlay_regions_disc,
# overlay_one_region_disc, overlay_slave_disc, overlay_slave_stale_disc, overlay_lib_disc, overlay_lib_shared_disc, overlay_mixed_disc, overlay_math_disc, overlay_math_resident_disc, overlay_math_sine_disc, overlay_math_two_disc, overlay_lib_alone_bin, overlay_lib_program_bin, overlay_big_fits_bin, overlay_cxx_in_c_bin and overlay_cross_regions_bin, then each of those
# that must not build alone.

cmake_minimum_required(VERSION 3.21)
project(overlay LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The three overlays, the same for the three discs: a program's overlays are its own (saturn_add_overlay names it).
foreach(_program IN ITEMS overlay overlay_high overlay_background)
	saturn_add_overlay(${_program} ALPHA SOURCES alpha.c)
	saturn_add_overlay(${_program} BETA SOURCES beta.c)
	saturn_add_overlay(${_program} GAMMA SOURCES gamma.c)
endforeach()

# 32 KB: each overlay is some 200 bytes, so the region's size is the one given, not the largest overlay's.
saturn_add_disc(overlay
	SOURCES main.c
	OVERLAY_REGION LOW 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY")

saturn_add_disc(overlay_high
	SOURCES main.c
	OVERLAY_REGION HIGH 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY HIGH")

# The same program with its loads in the background (#908), and DELTA, 64 KB, whose load takes many frames: its region
# is 96 KB.
saturn_add_overlay(overlay_background DELTA SOURCES delta.c)
saturn_add_disc(overlay_background
	SOURCES main.c
	OVERLAY_REGION LOW 0x18000
	IP_TITLE "SATURN-FULLSET OVERLAY BACKGROUND")
target_compile_definitions(overlay_background PRIVATE OVERLAY_TEST_BACKGROUND)

# The overlay's bytes brought by the program (#1267): ALPHA and BETA, their files copied, and ALPHA's packed, into files
# of the program's own, which the build makes once the link has written them; and its control, which changes nothing
# before the loads that must be refused.
find_program(SATPACK satpack HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS REQUIRED)
foreach(_program IN ITEMS overlay_bytes overlay_bytes_control)
	saturn_add_overlay(${_program} ALPHA SOURCES alpha.c)
	saturn_add_overlay(${_program} BETA SOURCES beta.c)
	saturn_overlay_file(${_program} ALPHA _alpha)
	saturn_overlay_file(${_program} BETA _beta)
	set(_own_files "${CMAKE_CURRENT_BINARY_DIR}/${_program}.own")
	add_custom_command(OUTPUT "${_own_files}/ALPHA.RAW" "${_own_files}/BETA.RAW" "${_own_files}/ALPHA.LZ4"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_own_files}"
		COMMAND "${CMAKE_COMMAND}" -E copy "${_alpha}" "${_own_files}/ALPHA.RAW"
		COMMAND "${CMAKE_COMMAND}" -E copy "${_beta}" "${_own_files}/BETA.RAW"
		COMMAND "${SATPACK}" lz4 "${_alpha}" "${_own_files}/ALPHA.LZ4"
		DEPENDS "${_alpha}" "${_beta}" "${SATPACK}"
		VERBATIM)
	saturn_add_disc(${_program}
		SOURCES bytes_main.c
		LIBRARIES bcl
		FILES "${_own_files}/ALPHA.RAW" "${_own_files}/BETA.RAW" "${_own_files}/ALPHA.LZ4"
		OVERLAY_REGION HIGH 0x1000
		IP_TITLE "SATURN-FULLSET OVERLAY BYTES")
endforeach()
target_compile_definitions(overlay_bytes_control PRIVATE OVERLAY_TEST_BYTES_CONTROL)

# The slave's cache purged by the load (#1201): two overlays in one region, run and read by the slave; and its control,
# the same program without overlay_slave_purge_set().
foreach(_program IN ITEMS overlay_slave overlay_slave_stale)
	saturn_add_overlay(${_program} SLAVEA SOURCES slave_a.c)
	saturn_add_overlay(${_program} SLAVEB SOURCES slave_b.c)
	saturn_add_disc(${_program}
		SOURCES slave_main.c
		OVERLAY_REGION HIGH 0x1000
		IP_TITLE "SATURN-FULLSET OVERLAY SLAVE")
endforeach()
target_compile_definitions(overlay_slave_stale PRIVATE OVERLAY_TEST_SLAVE_STALE)

# An overlay of 4 KB of table: in a region of 1 KB it must not link; in one of 8 KB it does (the control).
saturn_add_overlay(overlay_too_big BIG SOURCES big.c)
saturn_add_program(overlay_too_big
	SOURCES failing.c
	OVERLAY_REGION LOW 0x400)
saturn_add_overlay(overlay_big_fits BIG SOURCES big.c)
saturn_add_program(overlay_big_fits
	SOURCES failing.c
	OVERLAY_REGION LOW 0x2000)

# CROSSA calls CROSSB's function: ld's NOCROSSREFS must stop the link.
saturn_add_overlay(overlay_cross CROSSA SOURCES cross_a.c)
saturn_add_overlay(overlay_cross CROSSB SOURCES cross_b.c)
saturn_add_program(overlay_cross
	SOURCES cross.c
	OVERLAY_REGION HIGH 0x1000)

# Several regions (#1119): ZONES and NEXT in high work RAM, one after the other, and STAGE in low, 96 KB for DELTA's 64.
# NEAR, in NEXT, calls ALPHA, in ZONES.
saturn_add_overlay(overlay_regions ALPHA SOURCES alpha.c REGION ZONES)
saturn_add_overlay(overlay_regions GAMMA SOURCES gamma.c REGION STAGE)
saturn_add_overlay(overlay_regions BETA SOURCES beta.c REGION ZONES)
saturn_add_overlay(overlay_regions DELTA SOURCES delta.c REGION STAGE)
saturn_add_overlay(overlay_regions NEAR SOURCES near.c REGION NEXT)
saturn_add_disc(overlay_regions
	SOURCES regions.c
	OVERLAY_REGION ZONES HIGH 0x4000 STAGE LOW 0x18000 NEXT HIGH 0x1000
	IP_TITLE "SATURN-FULLSET OVERLAY REGIONS")

# Its control: the same program with the four overlays in one region, where a load takes out what the other half needs.
saturn_add_overlay(overlay_one_region ALPHA SOURCES alpha.c)
saturn_add_overlay(overlay_one_region GAMMA SOURCES gamma.c)
saturn_add_overlay(overlay_one_region BETA SOURCES beta.c)
saturn_add_overlay(overlay_one_region DELTA SOURCES delta.c)
saturn_add_disc(overlay_one_region
	SOURCES regions.c
	OVERLAY_REGION ZONES LOW 0x18000
	IP_TITLE "SATURN-FULLSET OVERLAY ONE REGION")
target_compile_definitions(overlay_one_region PRIVATE OVERLAY_TEST_ONE_REGION)

# CROSSA and CROSSB each in a region of its own: the link lets the call by. And both in one of a program's two, where
# NOCROSSREFS must stop it as in a program with one.
saturn_add_overlay(overlay_cross_regions CROSSA SOURCES cross_a.c REGION ONE)
saturn_add_overlay(overlay_cross_regions CROSSB SOURCES cross_b.c REGION TWO)
saturn_add_program(overlay_cross_regions
	SOURCES cross.c
	OVERLAY_REGION ONE LOW 0x1000 TWO LOW 0x1000)
saturn_add_overlay(overlay_cross_within CROSSA SOURCES cross_a.c REGION ONE)
saturn_add_overlay(overlay_cross_within CROSSB SOURCES cross_b.c REGION ONE)
saturn_add_overlay(overlay_cross_within BIG SOURCES big.c REGION TWO)
saturn_add_program(overlay_cross_within
	SOURCES cross.c
	OVERLAY_REGION ONE HIGH 0x1000 TWO LOW 0x2000)

# C++ (#1058): the resident code and both overlays use cxx_test.h's inline function, template and class. CXXA has two
# files.
saturn_add_overlay(overlay_cxx CXXA SOURCES cxx_a.cpp cxx_a_second.cpp)
saturn_add_overlay(overlay_cxx CXXB SOURCES cxx_b.cpp)
saturn_add_disc(overlay_cxx
	SOURCES cxx_main.cpp
	OVERLAY_REGION LOW 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY CXX")

# An overlay in C++ of a program in C, which links the C++ runtime for it; and the same one with a static object that has
# a constructor, with one that has a destructor, and with a function's that has one, which must not build.
set(_cxx_big "")
foreach(_static IN ITEMS in_c constructor destructor atexit)
	saturn_add_overlay(overlay_cxx_${_static} BIG SOURCES cxx_big.cpp)
	saturn_add_program(overlay_cxx_${_static}
		SOURCES failing.c
		OVERLAY_REGION LOW 0x2000)
	string(TOUPPER "${_static}" _define)
	target_compile_definitions(overlay_cxx_${_static} PRIVATE CXX_BIG_${_define})
	list(APPEND _cxx_big overlay_cxx_${_static})
endforeach()

# A library in the overlays (#1155): LIBA and LIBB each with libmic3d, and the program with it too. Its control: the
# overlays with no LIBRARIES, which call the program's one copy. And for the resident size, two programs that only link:
# libmic3d in the overlays alone, and in the program alone, neither's resident code calling it.
foreach(_program IN ITEMS overlay_lib overlay_lib_shared overlay_lib_alone overlay_lib_program)
	set(_libraries "")
	if(_program MATCHES "^overlay_lib(_alone)?$")
		set(_libraries LIBRARIES mic3d)
	endif()
	saturn_add_overlay(${_program} LIBA SOURCES lib_a.c ${_libraries})
	saturn_add_overlay(${_program} LIBB SOURCES lib_b.c ${_libraries})
endforeach()
saturn_add_disc(overlay_lib
	SOURCES lib_main.c
	LIBRARIES mic3d layer2d
	OVERLAY_REGION LOW 0x20000
	IP_TITLE "SATURN-FULLSET OVERLAY LIB")
target_compile_definitions(overlay_lib PRIVATE OVERLAY_TEST_RESIDENT)
saturn_add_disc(overlay_lib_shared
	SOURCES lib_main.c
	LIBRARIES mic3d layer2d
	OVERLAY_REGION LOW 0x20000
	IP_TITLE "SATURN-FULLSET OVERLAY LIB SHARED")
target_compile_definitions(overlay_lib_shared PRIVATE OVERLAY_TEST_RESIDENT OVERLAY_TEST_SHARED)
saturn_add_program(overlay_lib_alone
	SOURCES lib_main.c
	LIBRARIES layer2d
	OVERLAY_REGION LOW 0x20000)
saturn_add_program(overlay_lib_program
	SOURCES lib_main.c
	LIBRARIES mic3d layer2d
	OVERLAY_REGION LOW 0x20000)

# Overlays of C or C++ and assembly (#1167): MIXA, C; MIXB, C++; MIXL, C with a library of its own.
saturn_add_overlay(overlay_mixed MIXA SOURCES mix_a.c mix_a_asm.sx)
saturn_add_overlay(overlay_mixed MIXB SOURCES mix_b.cpp mix_b_asm.sx)
saturn_add_overlay(overlay_mixed MIXL SOURCES mix_l.c mix_l_asm.sx LIBRARIES layer2d)
saturn_add_disc(overlay_mixed
	SOURCES mix_main.c
	OVERLAY_REGION LOW 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY MIXED")

# libjanus's gamemath in the overlays (#1172): overlay_math's STAGE with libmic3d and gamemath of its own, the program
# with neither; overlay_math_resident, its reference, with libmic3d in the program; overlay_math_sine, where the
# resident code calls fix16_sin() too; and overlay_math_two, two overlays that each call it.
foreach(_program IN ITEMS overlay_math overlay_math_resident overlay_math_sine)
	set(_libraries LIBRARIES mic3d gamemath)
	set(_program_libraries "")
	if(_program STREQUAL "overlay_math_resident")
		set(_libraries "")
		set(_program_libraries LIBRARIES mic3d)
	endif()
	saturn_add_overlay(${_program} STAGE SOURCES math_stage.c ${_libraries})
	string(TOUPPER "${_program}" _title)
	string(REPLACE "_" " " _title "${_title}")
	saturn_add_disc(${_program}
		SOURCES math_main.c
		${_program_libraries}
		OVERLAY_REGION LOW 0x20000
		IP_TITLE "SATURN-FULLSET ${_title}")
endforeach()
# math_main.c's work area is libmic3d's type: the headers, without the library.
target_compile_options(overlay_math PRIVATE "-idirafter${SATURN_JANUS_STAGE}/include/mic3d")
target_compile_options(overlay_math_sine PRIVATE "-idirafter${SATURN_JANUS_STAGE}/include/mic3d")
target_compile_definitions(overlay_math_sine PRIVATE OVERLAY_TEST_SINE)
saturn_add_overlay(overlay_math_two MATHA SOURCES math_a.c LIBRARIES gamemath)
saturn_add_overlay(overlay_math_two MATHB SOURCES math_b.c LIBRARIES gamemath)
saturn_add_disc(overlay_math_two
	SOURCES math_main.c
	OVERLAY_REGION LOW 0x20000
	IP_TITLE "SATURN-FULLSET OVERLAY MATH TWO")
target_compile_definitions(overlay_math_two PRIVATE OVERLAY_TEST_TWO)
target_compile_options(overlay_math_two PRIVATE "-idirafter${SATURN_JANUS_STAGE}/include/mic3d")

# An overlay that includes the headers of its program's assets (#1217), one of each call that makes one. The sources are
# copies in the build's folder, made once, which overlay.py changes.
set(_assets "${CMAKE_CURRENT_BINARY_DIR}/assets_src")
foreach(_file IN ITEMS "assets_rock.obj:rock.obj" "assets_rock.obj:rockfile.obj" "../../samples/effects/coin.wav:coin.wav"
		"../jobs_collect/add.dsp:add.dsp")
	string(REPLACE ":" ";" _file "${_file}")
	list(GET _file 0 _from)
	list(GET _file 1 _to)
	if(NOT EXISTS "${_assets}/${_to}")
		configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${_from}" "${_assets}/${_to}.first" COPYONLY)
		file(RENAME "${_assets}/${_to}.first" "${_assets}/${_to}")
	endif()
endforeach()
saturn_add_overlay(overlay_assets ASSETS SOURCES assets_ovl.c)
# And headers of the project's own (#1232), each a number of <name>.txt that own_header.cmake writes: own_before's
# command and listing before saturn_add_disc; own_after's both after it; own_twice listed, and made too by a target of
# the project's that the program waits for, which mustn't run its command a second time; own_folder's in another folder,
# which only add_dependencies() says.
foreach(_name IN ITEMS own_before:11 own_after:12 own_twice:13 own_folder:14)
	string(REPLACE ":" ";" _name "${_name}")
	list(GET _name 1 _number)
	list(GET _name 0 _name)
	if(NOT EXISTS "${_assets}/${_name}.txt")
		file(WRITE "${_assets}/${_name}.txt" "${_number}\n")
	endif()
endforeach()
set(_own "${CMAKE_CURRENT_BINARY_DIR}/own_headers")
set(_own_script "${CMAKE_CURRENT_SOURCE_DIR}/own_header.cmake")
function(overlay_own_header name)
	add_custom_command(OUTPUT "${_own}/${name}.h"
		COMMAND "${CMAKE_COMMAND}" "-DIN=${_assets}/${name}.txt" "-DOUT=${_own}/${name}.h" "-DNAME=${name}"
			-P "${_own_script}"
		DEPENDS "${_assets}/${name}.txt" "${_own_script}"
		VERBATIM)
endfunction()
overlay_own_header(own_before)
overlay_own_header(own_twice)
saturn_asset_file(_rockfile "${_assets}/rockfile.obj" FORMAT mesh NAME ROCK.BIN SYMBOL rockfile)
saturn_add_disc(overlay_assets
	SOURCES assets_main.c "${_own}/own_before.h" "${_own}/own_twice.h"
	LIBRARIES mic3d
	FILES "${_rockfile}"
	OVERLAY_REGION HIGH 0x1000
	IP_TITLE "SATURN-FULLSET OVERLAY ASSETS")
saturn_add_asset(overlay_assets "${_assets}/rock.obj" FORMAT mesh)
saturn_add_asset(overlay_assets "${_assets}/coin.wav" FORMAT qoa)
saturn_add_button_art(overlay_assets STYLES fill)
saturn_add_dsp_program(overlay_assets "${_assets}/add.dsp")
target_sources(overlay_assets PRIVATE "${_own}/own_after.h")
overlay_own_header(own_after)
add_custom_target(overlay_own_twice DEPENDS "${_own}/own_twice.h")
add_subdirectory(own)
add_dependencies(overlay_assets overlay_own_twice overlay_own_folder)
target_include_directories(overlay_assets PRIVATE "${_own}")

# An overlay that defines what runs before it is loaded (#1218) must not link, each name in a program of its own; in an
# overlay of C and assembly, and in one with a library, too. Their control, overlay_start_ok, has the names as its own
# (static) or only calls them, and links.
set(_start_programs "")
foreach(_fault IN ITEMS user_init user_early_init main sys_start malloc watch_progress mixed lib ok)
	set(_program overlay_start_${_fault})
	set(_sources start_overlay.c)
	set(_libraries "")
	if(_fault STREQUAL "mixed")
		list(APPEND _sources start_asm.sx)
	elseif(_fault STREQUAL "lib")
		set(_libraries LIBRARIES layer2d)
	endif()
	saturn_add_overlay(${_program} START SOURCES ${_sources} ${_libraries})
	saturn_add_program(${_program}
		SOURCES start_main.c
		OVERLAY_REGION LOW 0x2000)
	string(TOUPPER "${_fault}" _define)
	target_compile_definitions(${_program} PRIVATE START_${_define})
	list(APPEND _start_programs ${_program})
endforeach()

# C++'s global operator new and delete (#1219): an overlay that defines one of them must not link, each replaceable form
# in a program of its own. Their control, overlay_operator_ok, with a library in its overlay too, uses them all and has a
# class with its own, and links.
set(_operator_programs "")
foreach(_form IN ITEMS new new_array new_nothrow new_array_nothrow new_aligned new_array_aligned new_aligned_nothrow
		new_array_aligned_nothrow delete delete_array delete_sized delete_array_sized delete_nothrow delete_array_nothrow
		delete_aligned delete_array_aligned delete_sized_aligned delete_array_sized_aligned delete_aligned_nothrow
		delete_array_aligned_nothrow ok)
	set(_program overlay_operator_${_form})
	set(_libraries "")
	if(_form STREQUAL "ok")
		set(_libraries LIBRARIES layer2d)
	endif()
	saturn_add_overlay(${_program} START SOURCES operator_overlay.cpp ${_libraries})
	saturn_add_program(${_program}
		SOURCES operator_main.cpp
		OVERLAY_REGION LOW 0x2000)
	string(TOUPPER "${_form}" _define)
	target_compile_definitions(${_program} PRIVATE OPERATOR_${_define})
	list(APPEND _operator_programs ${_program})
endforeach()

# A program alone has no IP.BIN to give its stacks (saturn.cmake): saturn_add_disc's defaults.
foreach(_program IN ITEMS overlay_too_big overlay_big_fits overlay_cross overlay_cross_regions
		overlay_cross_within ${_cxx_big} ${_start_programs} ${_operator_programs})
	target_link_options(${_program} PRIVATE
		"-Wl,--defsym=___master_stack=0x06004000" "-Wl,--defsym=___master_stack_end=0x06001E00"
		"-Wl,--defsym=___slave_stack=0x06001E00" "-Wl,--defsym=___slave_stack_end=0x06000E00")
endforeach()
