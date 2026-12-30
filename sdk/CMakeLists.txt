# Name:         CMakeLists.txt
# Description:  Janus, the SDK: libjanus built with CMake (no make, no bash), the disc build, the samples,
#               the test discs, and the install that projects outside the repository build against.
# Version:      0.2.12
# Created:      17-11-2026
# Modified:     29-12-2026 (0.2.12: tests/asserts, #1149), 29-12-2026 (0.2.11: tests/mic3d_cxx, #1151), 27-12-2026 (0.2.10: tests/netlink_guest, cheviman/saturn-chevoz#355), 27-12-2026 (0.2.9: samples/notices, #1095),
#               26-12-2026 (0.2.8: janus_docs, the documentation site, #440),
#               26-12-2026 (0.2.7: the headers compiled as C++, #1065),
#               21-12-2026 (0.2.6: SaturnRingLib's SGL folder, #932),
#               21-12-2026 (0.2.5: the host component, a game's logic on the PC, #27),
#               17-12-2026 (0.2.4: the 3D tech demo, #666, and EMBER TIDE, #664),
#               16-12-2026 (0.2.3: an install of a configuration that wasn't built fails, #829),
#               15-12-2026 (0.2.2: an install before the build says what to build, #816),
#               13-12-2026 (0.2.1: the fiber and menu samples, #738; the host tools checked against this tree,
#               #736), 09-12-2026 (0.2.0: SATURN_JANUS_TREE, a Janus another tree built, #622; #520's PCM end DMA disc)
# Author:       Sebastian Toyos

# Configure with the Saturn toolchain, and the host tools (tools/) already built:
#   cmake -S sdk -B build/sdk -G Ninja --toolchain cmake/sh2eb-elf.cmake -DSATURN_HOST_TOOLS=build/tools
#   cmake --build build/sdk
# The toolchain path is relative to sdk/: CMake looks for a relative toolchain file in the build
# folder, then in the source folder, never in the folder the command runs from.

cmake_minimum_required(VERSION 3.21)
project(janus VERSION 0.1.0 LANGUAGES C CXX ASM)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug, as libjanus's release.mk and debug.mk" FORCE)
endif()

# Janus is libyaul renamed (docs/decisions.md): sdk/janus is libyaul's tree written by rebrand.py, and
# its own build-files.mk says what gets compiled. The IP.BIN's security and area codes are the one thing
# it doesn't hold: they still come from the libyaul submodule, as they are.
set(LIBJANUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/janus" CACHE PATH "Janus: libyaul's tree, renamed")
set(LIBYAUL_IP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libyaul/libyaul/ip" CACHE PATH
	"libyaul's ip folder, whose blobs/ holds the IP.BIN's security and area codes")
set(SATURN_HOST_TOOLS "" CACHE PATH "Where the host tools (satdisc) were built")

# The host tools must be this tree's (#736): a fresh worktree pointed at tools another tree built ran an older
# satasset, which took a .bdf font for "unknown image type". In the repository, the tools' build writes
# host_tools.sources (tools/cmake/sources_stamp.cmake): every file they were compiled from with its SHA-256, and the
# SDK version janus prints (#737). Here it is checked against this tree, in the folder the build will run satasset
# from (saturn.cmake finds it the same way, under the same cache entry), and any difference stops the configure.
# The stamp and its files are configure dependencies: a tool's source changed, or the tools built again, makes the
# next build configure and check again. Outside the repository (an installed Janus) there is no tools/ to check.
set(_saturn_stamp_script "${CMAKE_CURRENT_SOURCE_DIR}/../tools/cmake/sources_stamp.cmake")
if(EXISTS "${_saturn_stamp_script}")
	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(SATURN_SATASSET)
		include("${_saturn_stamp_script}")
		get_filename_component(_saturn_tools_dir "${SATURN_SATASSET}" DIRECTORY)
		saturn_sources_stamp_check("${_saturn_tools_dir}/host_tools.sources" "${CMAKE_CURRENT_SOURCE_DIR}/.."
			_saturn_tools_stale "sdk-version=${PROJECT_VERSION}")
		# Each path in its normal form: the stamp names them from "sdk/..", and libjanus.cmake names some of the same
		# headers with a "./" (bcl.h): two spellings of one file are two rules for it in Ninja, which stops the build.
		set(_saturn_tools_depends "")
		foreach(_saturn_file IN LISTS _saturn_tools_stale_FILES)
			cmake_path(SET _saturn_file NORMALIZE "${_saturn_file}")
			list(APPEND _saturn_tools_depends "${_saturn_file}")
		endforeach()
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_saturn_tools_depends})
		if(_saturn_tools_stale)
			message(FATAL_ERROR "The host tools in ${_saturn_tools_dir} weren't built from this tree (#736): "
				"${_saturn_tools_stale}. Build them from this tree's tools/ (cmake --build <their folder> --config Release, "
				"tools/README.md) and configure again.")
		endif()
	endif()
endif()

# A Janus another build tree of this sdk built (#622): a project that adds sdk/ links <tree>/janus, the stage that
# tree's janus_stage target makes, as it would link an installed Janus, and builds no Janus of its own. The SDK's
# checks that build a program of their own pass their reference tree here (tests/buildtree.py's janus_args), after
# building its janus_stage under the tree's lock: whether the stage is up to date is the tree's own build's answer, so
# a Janus source changed since makes that build compile it again, or fail. One configuration only: a tree of a
# generator with several keeps each one's archives in lib/<config>, which this doesn't pick. A check that asks for
# another Janus is given a build the tree keeps for that set of options (#675), which the check below holds it to.
set(SATURN_JANUS_TREE "" CACHE PATH "A build tree of this sdk whose built Janus (its janus/ stage) to link, instead of building Janus here")
if(SATURN_JANUS_TREE)
	if(CMAKE_CONFIGURATION_TYPES)
		message(FATAL_ERROR "SATURN_JANUS_TREE: a generator with several configurations builds its own Janus")
	endif()
	if(NOT EXISTS "${SATURN_JANUS_TREE}/janus/lib/libjanus.a")
		message(FATAL_ERROR "SATURN_JANUS_TREE: no janus/lib/libjanus.a in ${SATURN_JANUS_TREE}: build its janus_stage first")
	endif()
	# The tree's Janus is built with the tree's configuration and Janus options: a project that asks for others can't
	# link it, and must say so rather than link it (#622: log.py's debug and noassert builds passed SATURN_JANUS_TREE
	# before their own -DCMAKE_BUILD_TYPE=Debug and -DLIBJANUS_DEBUG_RELEASE=0, and linked a Release Janus with
	# asserts; their A.BIN differed from their own Janus's). Here only what the project was given is in its cache, as
	# libjanus.cmake isn't read; LIBJANUS_DIR is a path, which buildtree's check of SATURN_SDK answers for.
	get_cmake_property(_saturn_cache CACHE_VARIABLES)
	set(_saturn_janus_entries CMAKE_BUILD_TYPE)
	foreach(_entry IN LISTS _saturn_cache)
		if(_entry MATCHES "^LIBJANUS_" AND NOT _entry STREQUAL "LIBJANUS_DIR")
			list(APPEND _saturn_janus_entries ${_entry})
		endif()
	endforeach()
	load_cache("${SATURN_JANUS_TREE}" READ_WITH_PREFIX _saturn_tree_ ${_saturn_janus_entries})
	foreach(_entry IN LISTS _saturn_janus_entries)
		if(NOT "${${_entry}}" STREQUAL "${_saturn_tree_${_entry}}")
			message(FATAL_ERROR "SATURN_JANUS_TREE: ${_entry} is '${${_entry}}' here and '${_saturn_tree_${_entry}}' in "
				"${SATURN_JANUS_TREE}, whose Janus was built with it: this project builds its own Janus (no SATURN_JANUS_TREE)")
		endif()
	endforeach()
	set(SATURN_JANUS_STAGE "${SATURN_JANUS_TREE}/janus" CACHE INTERNAL "")
	set(SATURN_JANUS_STAGE_BUILT "${SATURN_JANUS_STAGE}/lib" CACHE INTERNAL "")
else()
	include(cmake/libjanus.cmake)
endif()
set(SATURN_IP_SX "${LIBJANUS_DIR}/libjanus/ip/ip.sx")
set(SATURN_IP_DIR "${LIBYAUL_IP_DIR}")
include(cmake/saturn.cmake)
include(cmake/saturnringlib.cmake)

option(SATURN_BUILD_SAMPLES "Build the samples" ON)
if(SATURN_BUILD_SAMPLES)
	add_subdirectory(samples/hello)
	add_subdirectory(samples/tga)
	# libfiber's and libmenu's samples (#738), the examples of their guides.
	add_subdirectory(samples/fiber)
	add_subdirectory(samples/menu)
	add_subdirectory(samples/timing)
	add_subdirectory(samples/input)
	# The Saturn's buttons (#1191): the pad, with what is held lit on it.
	add_subdirectory(samples/buttons)
	add_subdirectory(samples/wheel_force)
	add_subdirectory(samples/pc_link)
	add_subdirectory(samples/reload)
	add_subdirectory(samples/net_echo)
	add_subdirectory(samples/asset)
	add_subdirectory(samples/palette)
	add_subdirectory(samples/tiles)
	add_subdirectory(samples/split)
	add_subdirectory(samples/japanese)
	add_subdirectory(samples/editors)
	add_subdirectory(samples/pcm)
	add_subdirectory(samples/viewer)
	# A model animated by its points (#1047): a robot's walk from eight COLLADA files.
	add_subdirectory(samples/walker)
	add_subdirectory(samples/fade)
	add_subdirectory(samples/notices)
	add_subdirectory(tests/notices_halt)
	# The crash screen's silence (#1213).
	add_subdirectory(tests/crash_sound)
	# The high-resolution sample (#417): libmic3d at 704 x 224 under translucent boxes.
	add_subdirectory(samples/hires)
	add_subdirectory(samples/files)
	add_subdirectory(samples/blend)
	# The 3D tech demo (#666): libmic3d's models lit flat and depth-cued, on both SH-2s.
	add_subdirectory(samples/demo3d)
	# The stream sample (#175) plays through Janus's 68000 sound driver, which needs the 68k toolchain: built when
	# it is there, as the SDK's build needs that toolchain for nothing else (saturn_m68k.cmake).
	saturn_m68k_found(_saturn_m68k_found)
	if(_saturn_m68k_found)
		add_subdirectory(samples/stream)
		# The music sample (#17) plays from the disc through the same driver.
		add_subdirectory(samples/music)
		# The effects sample (#1096) plays sounds kept in memory as QOA over that music.
		add_subdirectory(samples/effects)
		# Sounds with a place (#1242): three sources round you in 3D.
		add_subdirectory(samples/sound_place)
		# The programs sample (#1138): two programs that start each other, each with the driver running.
		add_subdirectory(samples/programs)
		# The video sample (#400) plays a video and its sound from the disc.
		add_subdirectory(samples/video)
	else()
		message(STATUS "samples/stream, samples/music, samples/effects, samples/programs and samples/video not built: no m68k-elf toolchain (SATURN_M68K_TOOLCHAIN, sdk/toolchain/README.md)")
	endif()
	# libgame2d's samples (#46) play sounds, so they need the same toolchain.
	if(_saturn_m68k_found)
		add_subdirectory(samples/primitives)
		add_subdirectory(samples/pong)
		add_subdirectory(samples/net_pong)
		# EMBER TIDE (#664), the SDK 0.1's 2D game.
		add_subdirectory(samples/ember_tide)
	else()
		message(STATUS "samples/primitives, samples/pong and samples/ember_tide not built: no m68k-elf toolchain")
	endif()
endif()

# The tests that build a disc; the frame check of each is run with node and Python (sdk/README.md).
option(SATURN_BUILD_TESTS "Build the test discs" ON)
if(SATURN_BUILD_TESTS)
	add_subdirectory(tests/headers_cxx)
	add_subdirectory(tests/layer2d)
	add_subdirectory(tests/asserts)
	add_subdirectory(tests/fx)
	add_subdirectory(tests/loading)
	add_subdirectory(tests/gradation)
	add_subdirectory(tests/planes)
	add_subdirectory(tests/planes_shared)
	add_subdirectory(tests/page_planes)
	add_subdirectory(tests/cell_cache)
	add_subdirectory(tests/fade_mix)
	add_subdirectory(tests/map_pictures)
	add_subdirectory(tests/rotation)
	add_subdirectory(tests/rotation_camera)
	add_subdirectory(tests/sprite_types)
	add_subdirectory(tests/modes)
	add_subdirectory(tests/mic3d)
	add_subdirectory(tests/light_tables)
	# gst_put's tables in a RAM cartridge and from every memory it takes (#1195, mic3d_gst_cart.py).
	add_subdirectory(tests/mic3d_gst_cart)
	add_subdirectory(tests/mic3d_guard)
	add_subdirectory(tests/mic3d_many)
	add_subdirectory(tests/mic3d_bones)
	add_subdirectory(tests/mic3d_lists)
	add_subdirectory(tests/mic3d_call_mask)
	add_subdirectory(tests/mic3d_view_distance)
	add_subdirectory(tests/mic3d_clear)
	add_subdirectory(tests/mic3d_sprites)
	add_subdirectory(tests/mic3d_divu)
	add_subdirectory(tests/mic3d_cxx)
	add_subdirectory(tests/mic3d_link)
	add_subdirectory(tests/model)
	add_subdirectory(tests/model_editor)
	add_subdirectory(tests/sh2_exceptions)
	add_subdirectory(tests/sh2_write_error)
	add_subdirectory(tests/sh2_irq_hold)
	add_subdirectory(tests/sh2_divu)
	add_subdirectory(tests/dbgio_utf8)
	add_subdirectory(tests/dbgio_planes)
	add_subdirectory(tests/dbgio_erase)
	add_subdirectory(tests/dbgio_colours)
	add_subdirectory(tests/dbgio_wide)
	add_subdirectory(tests/dbgio_background)
	add_subdirectory(tests/cd_first_read)
	add_subdirectory(tests/cpu_dual_restart)
	add_subdirectory(tests/cpu_sync_mutex)
	# Saved games packed record by record (#1226, save_pack.py).
	add_subdirectory(tests/save_pack)
	add_subdirectory(tests/dbgio_blank)
	add_subdirectory(tests/draw_list_heap)
	add_subdirectory(tests/draw_list_hss)
	add_subdirectory(tests/draw_list_windows)
	add_subdirectory(tests/draw_list_kept)
	add_subdirectory(tests/draw_list_memory)
	add_subdirectory(tests/draw_list_cmdts)
	add_subdirectory(tests/draw_list_run_arrays)
	add_subdirectory(tests/draw_list_frames)
	add_subdirectory(tests/draw_list_region)
	add_subdirectory(tests/draw_list_auto)
	add_subdirectory(tests/draw_list_see_through)
	add_subdirectory(tests/text_run)
	add_subdirectory(tests/sprite_turn)
	add_subdirectory(tests/vdp2_split)
	add_subdirectory(tests/vdp1_env_modes)
	add_subdirectory(tests/vdp1_srca)
	add_subdirectory(tests/vdp1_endcode)
	add_subdirectory(tests/vdp1_timing)
	add_subdirectory(tests/vdp1_change)
	add_subdirectory(tests/vdp1_commit)
	add_subdirectory(tests/vdp1_late)
	add_subdirectory(tests/vdp1_together)
	add_subdirectory(tests/vdp1_vbe)
	add_subdirectory(tests/vdp1_vbe_sweep)
	add_subdirectory(tests/vdp1_erase_cover)
	add_subdirectory(tests/vdp1_first_list)
	add_subdirectory(tests/vdp1_interval)
	add_subdirectory(tests/vdp1_unread_put)
	add_subdirectory(tests/vdp1_window_put)
	add_subdirectory(tests/vdp1_sync_order)
	add_subdirectory(tests/vdp1_change_irq)
	add_subdirectory(tests/vdp1_vertex)
	add_subdirectory(tests/vdp1_transp)
	add_subdirectory(tests/intback_session)
	add_subdirectory(tests/intback_display)
	add_subdirectory(tests/clock_change)
	add_subdirectory(tests/vdp1_gouraud)
	add_subdirectory(tests/ramctl)
	add_subdirectory(tests/rdbs_cpu)
	add_subdirectory(tests/text)
	add_subdirectory(tests/font_file)
	add_subdirectory(tests/cc_ratio)
	add_subdirectory(tests/scrn_sf_cc)
	add_subdirectory(tests/pn_timing)
	add_subdirectory(tests/dispoff)
	add_subdirectory(tests/tvstat_dispoff)
	add_subdirectory(tests/vblank_exlten)
	add_subdirectory(tests/external_screen)
	add_subdirectory(tests/scu_mac)
	add_subdirectory(tests/scu_ist)
	add_subdirectory(tests/scu_mask_chg)
	add_subdirectory(tests/scu_aiack)
	add_subdirectory(tests/pcm_dma_end)
	add_subdirectory(tests/mult_timing)
	add_subdirectory(tests/pc_link_guest)
	add_subdirectory(tests/net_guest)
	add_subdirectory(tests/netlink_guest)
	# The benchmark (#698), which every change for speed is measured with (sdk/tests/bench.py).
	add_subdirectory(tests/bench)
	# Two samples' models, measured as saturn_add_model_cost measures a game's (#1048, #1050).
	add_subdirectory(tests/model_cost)
	add_subdirectory(tests/scu_dma_illegal)
	add_subdirectory(tests/scu_dma_off)
	# Each rule of what the SCU's DMA takes broken at its call (#1154, dma_refused.py).
	add_subdirectory(tests/dma_refused)
	# The probes that wait for a console (console_probes.py runs them on the native).
	add_subdirectory(tests/console_probes)
	# The SAROO's 8 MB of RAM (#1062): the console's disc and the two a PC can run whole.
	add_subdirectory(tests/saroo_ram)
	# libgame2d's (#46) play sounds, so they need the 68k toolchain, as its samples.
	saturn_m68k_found(_saturn_m68k_found)
	if(_saturn_m68k_found)
		add_subdirectory(tests/programs)
		add_subdirectory(tests/game2d)
	else()
		message(STATUS "tests/game2d not built: no m68k-elf toolchain")
	endif()
endif()

# The install, after the build: Janus for projects outside this repository (janus new, in tools/).
#   cmake --install build/sdk --prefix <folder>
# The folder takes libyaul's own install layout (env.mk's install rules, make-ip), which a toolchain's
# folder is meant to hold: libyaul installs itself into the toolchain's (JANUS_PREFIX). There, Janus's
# toolchain file finds the GCC beside it with nothing to set.
#   sh2eb-elf/lib, sh2eb-elf/include   libjanus as the stage holds it (libjanus.cmake)
#   share/janus/ip                     ip.sx and the blobs of build-files.mk's IP_FILES
#   share/janus/cmake                  the toolchain file, saturn_add_disc and find_package(Janus)
#   share/janus/template               what janus new copies
#   share/janus/template-2d            what janus new --2d puts over it (#20)
#   share/janus/vscode                 the VS Code extension (janus.vsix) and its files
# The host tools (satdisc, janus) install from tools/ into bin/ of the same folder.
include(CMakePackageConfigHelpers)
# An install takes what the build made. Without it CMake stops at janus.vsix, the file it makes, with "file INSTALL
# cannot find ... File exists.", which names no step: the first rule says which (#816).
install(CODE "if(NOT EXISTS \"${CMAKE_CURRENT_BINARY_DIR}/janus.vsix\")
	message(FATAL_ERROR \"Janus isn't built (no janus.vsix). Build it first, then install:\n\"
		\"  cmake --build \\\"${CMAKE_BINARY_DIR}\\\" --config \${CMAKE_INSTALL_CONFIG_NAME}\")
endif()")
# Nor does it take a configuration that wasn't built (#829): install(DIRECTORY) copies what the stage holds, so it
# exited 0 with no libjanus.a after --config Debug where only Release was built, and after janus_vsix alone. The file
# looked for is a start object: janus_stage copies it only after every library is archived (libjanus.cmake), so a build
# of some targets doesn't pass either. The folder is set on its own because SATURN_JANUS_STAGE_BUILT holds $<CONFIG>
# under several configurations, and CMake runs such code only for the names it knows: a mistyped --config leaves no
# folder, and fails too.
install(CODE "set(_janus_built \"${SATURN_JANUS_STAGE_BUILT}\")")
install(CODE "if(NOT EXISTS \"\${_janus_built}/janus-crt0.o\")
	message(FATAL_ERROR \"Janus isn't built for the configuration \${CMAKE_INSTALL_CONFIG_NAME} (no libraries for it in \"
		\"${SATURN_JANUS_STAGE}/lib). Build it first, then install:\n\"
		\"  cmake --build \\\"${CMAKE_BINARY_DIR}\\\" --config \${CMAKE_INSTALL_CONFIG_NAME}\")
endif()")
# Under a generator with several configurations the stage holds each one's archives and start objects in
# lib/<config> (#433): the install takes the configuration asked of it (cmake --install --config <config>) into
# lib/, where a single configuration's are, and none of the configurations' folders.
get_property(_sdk_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_sdk_multi_config)
	set(_sdk_config_folders "")
	foreach(_config IN LISTS CMAKE_CONFIGURATION_TYPES)
		list(APPEND _sdk_config_folders REGEX "/lib/${_config}$" EXCLUDE)
	endforeach()
	install(DIRECTORY "${SATURN_JANUS_STAGE}/" DESTINATION sh2eb-elf ${_sdk_config_folders})
	install(DIRECTORY "${SATURN_JANUS_STAGE_BUILT}/" DESTINATION sh2eb-elf/lib)
else()
	install(DIRECTORY "${SATURN_JANUS_STAGE}/" DESTINATION sh2eb-elf)
endif()
# The blobs come from the libyaul submodule as they are, as the repository's build takes them
# (docs/decisions.md): libyaul's own install copies them to share/janus/ip the same way.
foreach(_file IN LISTS LIBJANUS_IP_FILES)
	string(REGEX REPLACE "^ip/" "" _rel "${_file}")
	get_filename_component(_rel_dir "${_rel}" DIRECTORY)
	if(_rel MATCHES "^blobs/")
		set(_src "${LIBYAUL_IP_DIR}/${_rel}")
	else()
		set(_src "${LIBJANUS_DIR}/libjanus/${_file}")
	endif()
	install(FILES "${_src}" DESTINATION "share/janus/ip/${_rel_dir}")
endforeach()
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/JanusConfigVersion.cmake"
	VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
install(FILES
	cmake/package/JanusConfig.cmake
	"${CMAKE_CURRENT_BINARY_DIR}/JanusConfigVersion.cmake"
	cmake/sh2eb-elf.cmake
	cmake/saturn.cmake
	cmake/saturn_asset.cmake
	cmake/saturn_copy.cmake
	cmake/saturn_tracks_clean.cmake
	cmake/saturn_build_id.cmake
	cmake/saturn_overlay_cxx.cmake
	cmake/saturn_overlay_gamemath.cmake
	cmake/saturn_overlay_libraries.cmake
	cmake/saturn_overlay_mixed.cmake
	cmake/saturn_text.cmake
	cmake/saturn_host.cmake
	cmake/saturn_make_ip.cmake
	cmake/saturn_m68k.cmake
	cmake/m68k-sound-ram.ld
	cmake/janus_flags.cmake
	cmake/janus-stage.specs
	cmake/janus-assert.specs
	DESTINATION share/janus/cmake)
# Janus's 68000 sound driver's sources, beside cmake/ as in the repository, so saturn_add_sound_driver
# finds them the same way in both (#106).
# The disc that measures a model (#1048), found the same way.
install(DIRECTORY cost/ DESTINATION share/janus/cost)
# The Saturn's buttons (#1191), which saturn_add_button_art finds the same way, with the script that draws them and what it
# draws them from.
install(DIRECTORY art/ DESTINATION share/janus/art PATTERN "__pycache__" EXCLUDE)
install(FILES sound/vectors.sx sound/driver.c sound/slot.h sound/ring.h DESTINATION share/janus/sound)
# The PC's side of a game's logic (#27): its own files, and what it takes of Janus, laid out as in the repository, since
# the sources include each other's internal headers by their place. Its headers are these and not the installed
# Janus's: there every chip's are, and a game that writes a register would build and stop only when it runs.
install(DIRECTORY host/ DESTINATION share/janus/host)
file(GLOB _host_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/janus" CONFIGURE_DEPENDS
	janus/libjanus/gamemath/*.[ch] janus/libjanus/gamemath/gamemath/*.h janus/libjanus/gamemath/gamemath/color/*.h
	janus/libjanus/gamemath/gamemath/fix16/*.h janus/libjanus/gamemath/color/*.c
	janus/libjanus/gamemath/fix16/*.c janus/libjanus/gamemath/fix16/*.inc janus/libjanus/gamemath/fix16/*-internal.h
	janus/libjanus/kernel/input/*.h janus/libjanus/scu/bus/cpu/smpc/*.h janus/libjanus/scu/bus/cpu/smpc/smpc/*.h
	janus/libjanus/scu/bus/b/scsp/*.h janus/libjanus/scu/bus/b/scsp/scsp/*.h janus/libjanus/scu/scu/map.h
	janus/libgame2d/*-internal.h janus/libgame2d/game2d.h)
foreach(_file IN ITEMS actions animation buttons collision music scene sound)
	list(APPEND _host_files "libgame2d/${_file}.c")
endforeach()
foreach(_file IN LISTS _host_files)
	get_filename_component(_dir "${_file}" DIRECTORY)
	install(FILES "janus/${_file}" DESTINATION "share/janus/host/janus/${_dir}")
endforeach()
# The template's program is the hello sample itself, so a new project starts from what framecheck.py
# already checks.
install(DIRECTORY template/ DESTINATION share/janus/template)
install(FILES samples/hello/main.c DESTINATION share/janus/template)
# What changed from one release to the next, which janus update shows and janus migrate reads (#43).
install(FILES ../CHANGELOG.md DESTINATION share/janus)
# janus new --2d's (#20): the files that go over the template's, and EMBER TIDE's player for its sprite.
install(DIRECTORY template-2d/ DESTINATION share/janus/template-2d)
install(FILES samples/ember_tide/player.png DESTINATION share/janus/template-2d)
# The VS Code extension a new project's hover comes from (#45), packed as a VSIX by CMake alone, and its files
# as they are, so a test runs its hover with node: code --install-extension share/janus/vscode/janus.vsix
set(_vsix_sources package.json extension.js docs.js hover_check.js extension.vsixmanifest "[Content_Types].xml")
list(TRANSFORM _vsix_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/vscode/")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/janus.vsix"
	COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/vscode"
		"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/vsix" "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/janus.vsix"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/vscode/vsix.cmake"
	DEPENDS ${_vsix_sources} vscode/vsix.cmake
	COMMENT "Packing the Janus VS Code extension")
add_custom_target(janus_vsix ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/janus.vsix")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/janus.vsix" DESTINATION share/janus/vscode)
install(DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vsix/extension/" DESTINATION share/janus/vscode/extension)

# The documentation site and #44's check, by the build itself (#440): cmake --build build/sdk --target janus_docs, then
# open <build folder>/docs/html/index.html, which needs no network. Not part of the default build: it is the only target
# that needs Python and Doxygen, and with no Python there is no such target; build.py says what to do with no Doxygen.
find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
	add_custom_target(janus_docs
		COMMAND "${Python3_EXECUTABLE}" -u "${CMAKE_CURRENT_SOURCE_DIR}/docs/build.py" --check
			--out "${CMAKE_CURRENT_BINARY_DIR}/docs"
		USES_TERMINAL VERBATIM
		COMMENT "The documentation site")
endif()
