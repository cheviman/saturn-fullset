# Name:         CMakeLists.txt
# Description:  The host tools the SDK's build runs on the PC: satdisc (the disc image and its cue),
#               satasset (a source asset into C), satdsp (an SCU DSP program into C, #49), satscsp (an SCSP DSP
#               program into C, #1240), satsym (a
#               program's symbol table for its crash screen), janus (the SDK's command line),
#               satpack (a file compressed for the disc) and satvideo (a video for libcodec, #50); and, installed for a game's
#               own programs, the disc image's sources (#918), the check that reads a disc back and the disc maker's sources
#               (#1099). With SATURN_MODEL_EDITOR, satmodel, the model editor (#1049).
# Version:      0.12.0
# Created:      17-11-2026
# Modified:     31-12-2026 (0.12.0: satasset's pcm_stream.c, #1265); 30-12-2026 (0.11.0: satscsp, #1240); 30-12-2026 (0.10.4: satasset's mesh_bake.c, #699);
#               29-12-2026 (0.10.3: MSVC's runtime inside each tool, as the emulator satmodel links builds since f3ef7547, #1184);
#               28-12-2026 (0.10.2: janus's picture.c, #1090), 28-12-2026 (0.10.1: on Windows the tools take paths outside the ANSI code page, utf8.manifest, #1094);
#               27-12-2026 (0.10.0: share/janus/maker and check_disc.py installed, #1099);
#               27-12-2026 (0.9.2: janus's release.c, #440);
#               27-12-2026 (0.9.1: mesh_sheet.c, #1051);
#               27-12-2026 (0.9.0: satmodel, off by default, #1049);
#               27-12-2026 (0.8.5: mesh_cost.c, #1050);
#               26-12-2026 (0.8.4: mesh_view.c and vdp1_quad.c, #1048; 0.8.3: satasset's mesh_frames.c, dae.c and xml.c, #1047);
#               25-12-2026 (0.8.2: each program's name, version and author on Windows, #1036);
#               24-12-2026 (0.8.1: satasset's mesh_levels.c, #1015; 0.8.0: janus's updater, its launcher and its download script, #43; 0.7.2: satasset's mesh_opt.c, #699, and lamps.c, #957; 0.7.1: satvideo's threads, #987; satasset's module.c and module_song.c, #707);
#               22-12-2026 (0.7.0: satvideo, #50; 0.6.1: satasset's rate.c, #974);
#               21-12-2026 (0.6.0: satdisc_iso.c and .h installed in share/janus/disc, #918);
#               13-12-2026 (0.5.0: the sources stamp the SDK checks, #736; janus names the SDK's version, #737),
#               29-11-2026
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

# MSVC's runtime inside each program, as the package builds the tools (package/package.py) and as chevoz builds itself
# (cheviman/saturn-chevoz#374): satmodel links chevoz's core, and MSVC refuses objects made for two runtimes (LNK2038).
if(NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# One folder for every configuration, so the SDK finds the tools in the same place with
# single-config (Ninja, make) and multi-config (Visual Studio) generators.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
foreach(_config IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_config} "${CMAKE_BINARY_DIR}")
endforeach()

# stb_image is a third party's code (#33): created before the warning options below, so it takes none
# of ours (MSVC warns when one warning level overrides another, D9025) and builds with its own off.
add_library(stb_image OBJECT third_party/stb/stb_image.c)
if(MSVC)
	target_compile_options(stb_image PRIVATE /W0 /utf-8)
else()
	target_compile_options(stb_image PRIVATE -w)
endif()
# stb_truetype (public domain or MIT, tools/third_party/stb/stb_truetype.c says which copy) rasterizes satasset's
# TrueType and OpenType fonts (#695), a third party's code as stb_image is: built the same way. Its coverage is float
# arithmetic, and a font is the same bytes on every host only if no compiler fuses a multiply and an add (Clang
# does by default on ARM64, GCC on any FMA target): contraction is off.
add_library(stb_truetype OBJECT third_party/stb/stb_truetype.c)
if(MSVC)
	target_compile_options(stb_truetype PRIVATE /W0 /utf-8 /fp:precise)
else()
	target_compile_options(stb_truetype PRIVATE -w -ffp-contract=off)
endif()
# cJSON (MIT, tools/third_party/cjson, the copy sdk/tests/cjson's submodule holds at v1.7.15-48-gc859b25) is
# the JSON reader of satasset's glTF models (#141), a third party's code as stb_image is: built the same way.
add_library(cjson OBJECT third_party/cjson/cJSON.c)
if(MSVC)
	target_compile_options(cjson PRIVATE /W0 /utf-8)
else()
	target_compile_options(cjson PRIVATE -w)
endif()

# QOA's reference encoder and decoder (MIT, tools/third_party/qoa, #50), a third party's code as well: satasset's
# qoa format encodes with it.
add_library(qoa OBJECT third_party/qoa/qoa_impl.c)
if(MSVC)
	target_compile_options(qoa PRIVATE /W0 /utf-8)
else()
	target_compile_options(qoa PRIVATE -w)
endif()

if(MSVC)
	add_compile_options(/W4 /utf-8)
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
	add_compile_options(-Wall -Wextra -pedantic)
endif()

# The image's builder is its own file (#70): emu/ compiles it too, to boot a disc folder as the image satdisc writes.
add_executable(satdisc disc/satdisc.c disc/satdisc_iso.c)
if(WIN32)
	# CommandLineToArgvW: the arguments in UTF-16, since argv is in the ANSI code page (#1094).
	target_link_libraries(satdisc PRIVATE shell32)
endif()

# satasset converts a source asset into what a program compiles in (#33); model.c its 3D models (#85), colors.c
# their textures' tables (#704), mesh_opt.c their triangles into quads and mesh_bake.c those quads' characters (#699), mesh_levels.c their levels of detail (#1015)
# and lamps.c their light (#957), dae.c the COLLADA ones and mesh_frames.c the frames of the animated ones (#1047), pcm.c its
# sounds (#84) and rate.c the rate they are kept at (#974), chars.c the characters file of a font and po.c a game's strings (#38).
# The models' files are apart, with the text and memory functions they share with the others: the model editor converts with
# them too (#1049).
set(SATASSET_MODEL_SOURCES asset/model.c asset/colors.c asset/mesh_opt.c asset/mesh_bake.c asset/mesh_levels.c asset/lamps.c asset/gltf.c
	asset/dae.c asset/mesh_decide.c asset/mesh_doc.c asset/mesh_frames.c asset/mesh_view.c asset/vdp1_quad.c asset/mesh_cost.c asset/mesh_sheet.c frame/framecheck.c asset/xml.c asset/symbol.c asset/disc.c asset/chars.c asset/sjis.c
	asset/editor.c asset/tiled.c asset/tiled_xml.c asset/ldtk.c asset/aseprite.c)
list(TRANSFORM SATASSET_MODEL_SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
add_executable(satasset asset/satasset.c ${SATASSET_MODEL_SOURCES}
	asset/bones_mesh.c asset/pcm.c asset/fontfile.c asset/po.c
	asset/song.c asset/song_build.c asset/smf.c asset/sf2.c asset/module.c
	asset/module_song.c asset/audio.c asset/rate.c asset/qoa.c asset/pcm_stream.c
	# What the files of Tiled, LDtk and Aseprite become (#691); their readers are in the list above.
	asset/editor_out.c
	# libcodec's QOA decoder as it is: satasset decodes with it each file it writes (#50).
	"${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libcodec/qoa.c"
	$<TARGET_OBJECTS:stb_image> $<TARGET_OBJECTS:stb_truetype> $<TARGET_OBJECTS:cjson> $<TARGET_OBJECTS:qoa>)
# The song format (#107) writes the image Janus's driver reads, so it reads the layout from the headers the driver and
# libjanus read (scsp/song.h, scsp/sound.h): numbers only, the same for the host's compiler.
target_include_directories(satasset PRIVATE third_party/stb third_party/cjson "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libjanus/scu/bus/b/scsp")
if(NOT WIN32)
	# stb_image calls pow(): libm on Linux, part of libSystem on macOS (where -lm still links).
	target_link_libraries(satasset PRIVATE m)
endif()

# satdsp assembles an SCU DSP program into the words scu_dsp_program_load takes, and disassembles them (#49).
# dsp_dis.c is its own file: emu/ compiles it too, for the DSP's program in its dumps and its trace.
add_executable(satdsp dsp/satdsp.c dsp/dsp_asm.c dsp/dsp_dis.c)

# satscsp assembles a program of the SCSP's DSP, another chip, into the parts of scsp_dsp_program_t (#1240). Its
# test is tools/tests/satscsp, which also builds it.
add_executable(satscsp scsp_dsp/satscsp.c scsp_dsp/scsp_dsp_asm.c)
if(NOT WIN32)
	target_link_libraries(satscsp PRIVATE m)
endif()

# janus check and janus framecheck judge a frame with frame/framecheck.c (#658), the SDK's one frame check: stb_image
# reads the PNGs, cJSON expected.json.
# Its updater (#43) downloads and unpacks with the package's cmake, and checks with its own SHA-256.
add_executable(janus janus/janus.c janus/host.c janus/update.c janus/project.c janus/reload.c janus/link.c janus/console.c janus/picture.c janus/port.c janus/release.c janus/sha256.c frame/framecheck.c $<TARGET_OBJECTS:stb_image> $<TARGET_OBJECTS:cjson>)
target_include_directories(janus PRIVATE frame third_party/stb third_party/cjson)
# janus --version names the SDK it came with besides its own version (#737): the version in sdk/CMakeLists.txt's
# project(janus VERSION ...), the line tools/package/package.py names the package by, so the two can't disagree.
set(JANUS_SDK_LISTS "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/CMakeLists.txt")
file(STRINGS "${JANUS_SDK_LISTS}" JANUS_SDK_PROJECT REGEX "project\\(janus VERSION [0-9]+\\.[0-9]+\\.[0-9]+")
if(NOT JANUS_SDK_PROJECT MATCHES "project\\(janus VERSION ([0-9]+\\.[0-9]+\\.[0-9]+)")
	message(FATAL_ERROR "no project(janus VERSION <x.y.z>) in ${JANUS_SDK_LISTS}: janus --version takes the SDK's version from it")
endif()
set(JANUS_SDK_VERSION "${CMAKE_MATCH_1}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${JANUS_SDK_LISTS}")
target_compile_definitions(janus PRIVATE "JANUS_SDK_VERSION=\"${JANUS_SDK_VERSION}\"")
if(WIN32)
	# janus reload's tcp:<port>, the emulator's serial port (#28).
	target_link_libraries(janus PRIVATE ws2_32)
else()
	# stb_image's pow(), as for satasset.
	target_link_libraries(janus PRIVATE m)
endif()
# What janus update puts in the folder on PATH under each program's name (#43): it runs the current version's.
add_executable(janus_launcher janus/launcher.c janus/host.c)
set_target_properties(janus_launcher PROPERTIES OUTPUT_NAME launcher)
if(WIN32)
	# CommandLineToArgvW: the arguments in UTF-16, since argv is in the ANSI code page (host.c).
	target_link_libraries(janus PRIVATE shell32)
	target_link_libraries(janus_launcher PRIVATE shell32)
endif()

# satsym writes the symbol table a program carries for its crash screen (#25). jsym.c is the console's
# own reader of that table, compiled here too: lookup answers with the code the crash screen runs.
set(JSYM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libjanus/kernel/crash")
add_executable(satsym
	sym/satsym.c
	sym/elf.c
	sym/functions.c
	sym/dwarf_line.c
	sym/dwarf_info.c
	sym/debug.c
	sym/size.c
	sym/order.c
	sym/program.c
	sym/dwarf_frame.c
	sym/rows.c
	sym/jsym_write.c
	"${JSYM_DIR}/jsym.c")
# program_file.h, a program's file's header, which satsym program writes and program_exec() reads (#1138). It has a folder
# of its own: the sources stamp (below) takes every file of an include folder.
target_include_directories(satsym PRIVATE "${JSYM_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libjanus/kernel/sys/program")

# satpack compresses a file for the disc in one of the formats #34 measures. The encoders are the host's half of each
# format: libbcl's four (moved here from sdk/janus/tools/bcl, which only make built), LZ4 1.10.0's HC compressor
# (BSD-2-Clause) and LZSA 1.4.1's (zlib, its match finder CC0, libdivsufsort MIT). The decoders are the SDK's own
# files, compiled here as they are: satpack decodes every stream it writes with the code the SH-2 runs and refuses
# one that doesn't give the input back. Each third party's code is built with its warnings off, as stb_image's: the
# four encoders from sdk/janus/tools/bcl too, which lost their main, and PRS's its read past the input
# (pack/bcl/*.c).
set(BCL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libbcl")
set(LZSA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lzsa")
add_library(pack_third_party OBJECT
	pack/bcl/lz.c pack/bcl/rle.c pack/bcl/huffman.c pack/bcl/prs.c
	"${BCL_DIR}/lz4/lz4.c"
	third_party/lz4/lz4hc.c
	"${BCL_DIR}/lzsa/expand_block_v2.c"
	"${BCL_DIR}/lzsa/frame.c"
	"${LZSA_DIR}/shrink_inmem.c"
	"${LZSA_DIR}/shrink_context.c"
	"${LZSA_DIR}/shrink_block_v1.c"
	"${LZSA_DIR}/shrink_block_v2.c"
	"${LZSA_DIR}/matchfinder.c"
	"${LZSA_DIR}/libdivsufsort/lib/divsufsort.c"
	"${LZSA_DIR}/libdivsufsort/lib/divsufsort_utils.c"
	"${LZSA_DIR}/libdivsufsort/lib/sssort.c"
	"${LZSA_DIR}/libdivsufsort/lib/trsort.c")
target_include_directories(pack_third_party PRIVATE "${BCL_DIR}/lz4" "${BCL_DIR}/lzsa" "${LZSA_DIR}"
	"${LZSA_DIR}/libdivsufsort/include")
if(MSVC)
	target_compile_options(pack_third_party PRIVATE /W0 /utf-8)
else()
	target_compile_options(pack_third_party PRIVATE -w)
endif()
add_executable(satpack pack/satpack.c pack/pack_file.c
	"${BCL_DIR}/lz.c" "${BCL_DIR}/rle.c" "${BCL_DIR}/huffman.c" "${BCL_DIR}/prs.c"
	"${BCL_DIR}/bcl_lz4.c" "${BCL_DIR}/bcl_lzsa2.c"
	$<TARGET_OBJECTS:pack_third_party>)
target_include_directories(satpack PRIVATE pack/bcl third_party/lz4 "${BCL_DIR}" "${BCL_DIR}/lz4" "${BCL_DIR}/lzsa" "${LZSA_DIR}"
	"${LZSA_DIR}/libdivsufsort/include"
	# overlay_file.h, an overlay file's header, which satpack overlay writes and libjanus's loader reads (#905).
	"${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libjanus/kernel/mm")
if(NOT WIN32)
	target_link_libraries(satpack PRIVATE m)
endif()

# satvideo encodes a video into the codec libcodec decodes (#50, sdk/janus/libcodec/video.h): video/encode.c, its
# codebooks in video/vq.c, its threads in video/jobs.c (#987), the sound read and resampled by satasset's asset/audio.c and encoded by QOA's reference
# encoder, and libcodec's decoder as it is, which checks every chunk written.
add_executable(satvideo video/satvideo.c video/encode.c video/vq.c video/jobs.c asset/audio.c
	"${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libcodec/video.c"
	$<TARGET_OBJECTS:qoa>)
target_include_directories(satvideo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/janus/libcodec")
if(NOT WIN32)
	set(THREADS_PREFER_PTHREAD_FLAG ON)
	find_package(Threads REQUIRED)
	target_link_libraries(satvideo PRIVATE m Threads::Threads)
endif()

# The model editor (#1049): off by default, for what model/CMakeLists.txt says it takes to build.
option(SATURN_MODEL_EDITOR "Build satmodel, the model editor" OFF)
if(SATURN_MODEL_EDITOR)
	add_subdirectory(model)
endif()

# On Windows each program says what it is (#1036): a small program with no name, no version and no author that downloads
# another one is what an antivirus takes for a trojan.
if(WIN32)
	enable_language(RC)
	string(REPLACE "." "," RC_VERSION "${JANUS_SDK_VERSION},0")
	foreach(_tool IN ITEMS
			"satdisc|Makes a Saturn disc image and its cue"
			"satasset|Turns pictures, sounds, models and fonts into a Saturn program's data"
			"satdsp|Assembles the SCU DSP's programs"
			"satscsp|Assembles the SCSP DSP's programs"
			"satsym|A Saturn program's symbols, sizes and function order"
			"satpack|Compresses files for a Saturn disc"
			"satvideo|Encodes a video for Janus's libcodec"
			"janus|Janus's command line"
			"janus_launcher|Runs the current version of Janus's command line")
		string(REGEX MATCH "^[^|]+" RC_NAME "${_tool}")
		string(REGEX REPLACE "^[^|]+[|]" "" RC_DESCRIPTION "${_tool}")
		configure_file(version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/rc/${RC_NAME}.rc" @ONLY)
		target_sources(${RC_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/rc/${RC_NAME}.rc")
	endforeach()
endif()

# A path outside the ANSI code page (a folder named in Japanese on a Windows set to English) reaches argv with '?' in
# its place and fopen can't open it (#1094). utf8.manifest makes the code page of each of these programs UTF-8, so
# argv, fopen, stb_image and ffmpeg's command line are UTF-8 as on the other systems (Windows 10 1903 on; an older
# Windows ignores it). satdisc and janus don't need it: they use the wide calls themselves.
if(WIN32)
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/rc/utf8.rc"
		CONTENT "1 24 \"${CMAKE_CURRENT_SOURCE_DIR}/utf8.manifest\"\n" @ONLY)
	foreach(_tool IN ITEMS satasset satdsp satscsp satsym satpack satvideo)
		if(MSVC)
			target_sources(${_tool} PRIVATE utf8.manifest)
		else()
			# Resource 1 of type 24 (RT_MANIFEST) is the process's manifest.
			target_sources(${_tool} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/rc/utf8.rc")
		endif()
	endforeach()
endif()

# The sources stamp (#736): host_tools.sources beside the tools, every file they were built from with its SHA-256, and
# the SDK version janus prints. sdk/CMakeLists.txt checks it against its own tree at configure, so an SDK built with
# another tree's tools (a fresh worktree pointed at an older build) stops there and names the file that differs,
# instead of failing later on an asset the old satasset doesn't know.
include(cmake/sources_stamp.cmake)
saturn_sources_stamp(host_tools.sources ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
	TARGETS satasset satdisc satdsp satscsp satsym janus janus_launcher satpack satvideo VALUES "sdk-version=${JANUS_SDK_VERSION}")

# Into bin/ of the folder the SDK installs into (sdk/CMakeLists.txt), after the build:
#   cmake --install build/tools --config Release --prefix <folder>
install(TARGETS satdisc satasset satdsp satscsp satsym janus satpack satvideo RUNTIME DESTINATION bin)
install(TARGETS janus_launcher RUNTIME DESTINATION share/janus)
install(FILES janus/janus_download.cmake DESTINATION share/janus/cmake)
# The disc image's builder as sources, for a host program that makes a game's image on the player's computer (a disc
# maker, #918): the program is one executable on each system, which can't link satdisc (MSVC doesn't take MinGW's
# objects), so it compiles them in. find_package(Janus COMPONENTS disc) names the folder (SATURN_DISC_SOURCES).
install(FILES disc/satdisc_iso.c disc/satdisc_iso.h disc/check_disc.py DESTINATION share/janus/disc)
# The packing of a file for fs_load(), which the disc maker compiles too (pack_file.h, #1101), with libbcl's files and
# LZ4's. Flat: disc_maker.cmake takes them from here, or from their places in the repository.
install(FILES pack/pack_file.c pack/pack_file.h "${BCL_DIR}/fs_pack.h" "${BCL_DIR}/bcl.h" "${BCL_DIR}/bcl_lz4.c"
	"${BCL_DIR}/match_copy.h" "${BCL_DIR}/lz4/lz4.c" "${BCL_DIR}/lz4/lz4.h" third_party/lz4/lz4hc.c third_party/lz4/lz4hc.h
	DESTINATION share/janus/pack)
install(FILES third_party/lz4/LICENSE DESTINATION share/janus/pack RENAME LICENSE.lz4)
# The disc maker itself, sources for a game's own one (#1099): disc_maker_add, which find_package(Janus COMPONENTS disc)
# gives, and saturn_player_files, which a Saturn build takes too.
install(FILES
	maker/disc_maker.cmake maker/player_files.cmake maker/disc_maker.h maker/maker.h maker/main.c maker/make_disc.c
	maker/input.c maker/files.c maker/run.c maker/zip.c maker/inflate.c maker/inflate.h maker/window.c maker/letters.c
	maker/letters.h maker/folder_dialog.c maker/folder_dialog.h maker/font.bmp maker/version.rc.in
	maker/pack_disc_maker.py maker/README.md maker/README.player.txt
	DESTINATION share/janus/maker)
install(FILES utf8.manifest DESTINATION share/janus)
