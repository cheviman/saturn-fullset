# Name:         libjanus.cmake
# Description:  Builds libjanus with CMake alone, as its GNU make build does, and stages it as libjanus installs itself.
# Version:      0.4.0
# Created:      17-11-2026
# Modified:     29-12-2026 (0.4.0: each library built again without the words of its asserts and without them, #1149),
#               27-12-2026 (0.3.4: libnet's own include folders, #47),
#               24-12-2026 (0.3.3: libmic3d compiles with liblayer2d's headers, #700),
#               15-12-2026 (0.3.2: its linker scripts and specs files only those the lists name too, #815),
#               15-12-2026 (0.3.1: the stage's include/ holds only the headers the build-files.mk list, #801),
#               08-12-2026 (0.3.0: no library but libsgl includes the SGL face's headers or uses its names, #484)
# Author:       Sebastian Toyos

if(NOT LIBJANUS_DIR)
	message(FATAL_ERROR "LIBJANUS_DIR is not set")
endif()

set(_libjanus_build_files "${LIBJANUS_DIR}/libjanus/build-files.mk")
if(NOT EXISTS "${_libjanus_build_files}")
	message(FATAL_ERROR "sdk/janus not found: sdk/rebrand.py writes it from the libyaul submodule")
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libjanus_build_files}")

# tlsf is libjanus's own default (janus.env.in: JANUS_OPTION_MALLOC_IMPL="tlsf"), and the only value env.mk
# accepts besides empty. Empty doesn't build: kernel/mm/internal.c's __user_free then reaches an assert
# that nothing in that file declares.
set(LIBJANUS_MALLOC_IMPL "tlsf" CACHE STRING "libjanus's malloc implementation: tlsf, or empty to provide your own")
set_property(CACHE LIBJANUS_MALLOC_IMPL PROPERTY STRINGS "tlsf" "")
if(NOT LIBJANUS_MALLOC_IMPL STREQUAL "tlsf" AND NOT LIBJANUS_MALLOC_IMPL STREQUAL "")
	message(FATAL_ERROR "LIBJANUS_MALLOC_IMPL is '${LIBJANUS_MALLOC_IMPL}': libjanus's env.mk accepts only tlsf or empty")
endif()

include(${CMAKE_CURRENT_LIST_DIR}/libjanus_lists.cmake)
libjanus_read_lists("${_libjanus_build_files}" "${LIBJANUS_MALLOC_IMPL}")

include(${CMAKE_CURRENT_LIST_DIR}/janus_flags.cmake)
if(LIBJANUS_MALLOC_IMPL STREQUAL "tlsf")
	list(APPEND LIBJANUS_FLAGS_SHARED -DMALLOC_IMPL_TLSF)
endif()

# DEBUG_RELEASE is 1 in libjanus's default environment (janus.env.in: export DEBUG_RELEASE=1), and env.mk
# then adds -DDEBUG to its Release flags (SH_CFLAGS_shared_release): libjanus built in Release keeps its
# asserts (Janus's own checks are under DEBUG, and its asserts under not NDEBUG, below), the layers' stops
# on what the hardware won't take among them (docs/decisions.md, #103). 0 takes it out, as DEBUG_RELEASE
# empty does.
# Only libjanus's own compile gets it, the libraries of its tree included (liblayer2d, libtga...), as each
# of their make builds reads env.mk: a program's compile gets no -DDEBUG from make (build.pre.mk's
# SH_CFLAGS have none), so it isn't added to janus_flags.cmake's LIBJANUS_FLAGS_RELEASE, which programs
# also take (saturn.cmake). An installed Janus holds libjanus.a as it was built here, with or without.
set(LIBJANUS_DEBUG_RELEASE 1 CACHE BOOL "DEBUG_RELEASE of janus.env.in: libjanus built in Release keeps its asserts (-DDEBUG)")
set(_libjanus_flags_release ${LIBJANUS_FLAGS_RELEASE})
if(LIBJANUS_DEBUG_RELEASE)
	list(APPEND _libjanus_flags_release -DDEBUG)
else()
	# picolibc's assert.h, the standard one, asserts unless NDEBUG (#48)
	list(APPEND _libjanus_flags_release -DNDEBUG)
endif()

# An assert keeps its file's name, __FILE__, in the binary. make's is the absolute path the library was
# built from (the reference's gamemath holds /home/.../libyaul-src/libyaul/kernel/dbgio/dbgio.c), so a
# binary would depend on where the tree sits: D:/... on Windows and /mnt/d/... on Linux gave hello's
# A.BIN 78188 and 78252 bytes (#103). The two disagree and this one is chosen: the tree's own folder is
# taken off, which leaves the path make's ends in (libjanus/kernel/dbgio/dbgio.c), the same on every
# platform and in every checkout. Only the macros are mapped: the debug information keeps the absolute
# path, where a debugger looks for the source.
list(APPEND LIBJANUS_FLAGS_SHARED "-fmacro-prefix-map=${LIBJANUS_DIR}/=")

# The threshold of the log lines of libjanus and the libraries of its tree (#26): a program's own is saturn_add_disc's
# LOG_LEVEL. An installed Janus keeps the one it was built with.
set(LIBJANUS_LOG_LEVEL "" CACHE STRING
	"libjanus's log lines kept: error, warn, info, debug or trace; empty: debug in Debug, warn in any other build")
set_property(CACHE LIBJANUS_LOG_LEVEL PROPERTY STRINGS "" error warn info debug trace)
janus_log_level_flag(_libjanus_log_level "LIBJANUS_LOG_LEVEL" "${LIBJANUS_LOG_LEVEL}")

# Two clean builds of the same tree give the same libraries and start objects (#442). -flto names each object's
# bytecode sections with a random suffix (.gnu.lto_.inline.3ed0891b in one build of init.o, .3ed4a6b1 in the next),
# GCC's -frandom-seed gives it instead: one seed for each source, its path inside the tree, so two sources never share
# one and the folder the tree sits in doesn't enter it. A source's property, since CMake has no flag per object; it
# holds for the targets of this folder, where every library of the tree is made. Nothing else of those files changed
# between two builds (the archives' dates and owners are already zero: gcc-ar's default, D), and no program's A.BIN
# changes with the seed (docs/decisions.md, #442).
function(_libjanus_random_seeds target)
	get_target_property(_sources ${target} SOURCES)
	foreach(_src IN LISTS _sources)
		file(RELATIVE_PATH _rel "${LIBJANUS_DIR}" "${_src}")
		set_property(SOURCE "${_src}" PROPERTY COMPILE_OPTIONS "-frandom-seed=${_rel}")
	endforeach()
endfunction()

# Helper: apply libjanus's flags to a target.
# env.mk compiles .sx with the C flags, so C and ASM share the same set.
function(_libjanus_flags target)
	_libjanus_random_seeds(${target})
	target_compile_options(${target} PRIVATE
		"${LIBJANUS_FLAGS_SHARED}"
		"$<$<COMPILE_LANGUAGE:C,ASM>:${LIBJANUS_FLAGS_C}>"
		"$<$<COMPILE_LANGUAGE:CXX>:${LIBJANUS_FLAGS_CXX}>"
		"$<IF:$<CONFIG:Debug>,${LIBJANUS_FLAGS_DEBUG},${_libjanus_flags_release}>"
		"${_libjanus_log_level}"
	)
endfunction()

# Include directories from env.mk SHARED_INCLUDE_DIRS, relative to ${LIBJANUS_DIR}/libjanus.
set(_libjanus_include_dirs
	.
	bup
	ip
	libc/libc
	kernel
	kernel/dbgio
	kernel/input
	kernel/link
	kernel/watch
	gamemath
	scu
	scu/bus/a/cs0/arp
	scu/bus/a/cs0/dram-cart
	scu/bus/a/cs0/flash
	scu/bus/a/cs0/usb-cart
	scu/bus/a/cs2/cd-block
	scu/bus/a/cs2/saroo
	scu/bus/b/scsp
	scu/bus/b/vdp
	scu/bus/cpu
	scu/bus/cpu/smpc
)

set(_libjanus_src_root "${LIBJANUS_DIR}/libjanus")

# Build full paths for source lists, as CMake resolves relative sources against
# the including project's source directory, not libjanus's.
list(TRANSFORM LIBJANUS_LIB_SRCS PREPEND "${_libjanus_src_root}/" OUTPUT_VARIABLE LIBJANUS_LIB_SRCS_FULL)
list(TRANSFORM LIBJANUS_SUPPORT_SRCS PREPEND "${_libjanus_src_root}/" OUTPUT_VARIABLE LIBJANUS_SUPPORT_SRCS_FULL)

# Mark .sx sources as ASM so CMake invokes the compiler's preprocessor path.
foreach(_src IN LISTS LIBJANUS_LIB_SRCS_FULL LIBJANUS_SUPPORT_SRCS_FULL)
	get_filename_component(_src_name "${_src}" NAME)
	if(_src_name MATCHES "\\.sx$")
		set_source_files_properties("${_src}" PROPERTIES LANGUAGE ASM)
	endif()
endforeach()

# Stage directory: the layout libjanus's specs files expect.
set(SATURN_JANUS_STAGE "${CMAKE_BINARY_DIR}/janus" CACHE INTERNAL "")
# What each configuration builds of it (#433): the archives and the start objects, whose flags follow the
# configuration (_libjanus_flags: Debug's or Release's). Under a generator with several configurations (Ninja
# Multi-Config, Visual Studio, Xcode) a Debug program must link a Debug libjanus, so each configuration has its
# own folder, lib/<config>, which saturn.cmake puts ahead of lib/ in a program's -B and -L. The specs, the
# linker scripts and the headers are the same in every configuration and stay in lib/ and include/. With one
# configuration the folder is lib/ itself, as before: nothing in a single-configuration build moves.
get_property(_libjanus_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_libjanus_multi_config)
	set(SATURN_JANUS_STAGE_BUILT "${SATURN_JANUS_STAGE}/lib/$<CONFIG>" CACHE INTERNAL "")
else()
	set(SATURN_JANUS_STAGE_BUILT "${SATURN_JANUS_STAGE}/lib" CACHE INTERNAL "")
endif()

# Static library target.
add_library(janus STATIC ${LIBJANUS_LIB_SRCS_FULL})
set_target_properties(janus PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${SATURN_JANUS_STAGE_BUILT}"
	OUTPUT_NAME "janus"
)
_libjanus_flags(janus)
foreach(_dir IN LISTS _libjanus_include_dirs)
	target_include_directories(janus PRIVATE "${_libjanus_src_root}/${_dir}")
endforeach()
add_library(janus::janus ALIAS janus)
set_property(GLOBAL PROPERTY LIBJANUS_LIBRARY_TARGETS janus)

# Dependencies go one way (#484, docs/decisions.md): libsgl calls our libraries, and no library but libsgl
# includes one of the SGL face's headers or defines or calls one of its functions or variables. Each library is
# checked once it is archived, against libsgl/sgl_names.txt (gen_interface.py writes it from interface.json); a
# library that does fails its own build.
set(_libjanus_sgl_names "${LIBJANUS_DIR}/libsgl/sgl_names.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libjanus_sgl_names}")
function(_libjanus_sgl_names_check target name source_dir)
	add_custom_command(TARGET ${target} POST_BUILD
		COMMAND "${CMAKE_COMMAND}"
			"-DLIBRARY=${name}"
			"-DARCHIVE=$<TARGET_FILE:${target}>"
			"-DNM=${CMAKE_NM}"
			"-DNAMES=${_libjanus_sgl_names}"
			"-DSOURCES=${source_dir}"
			-P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/sgl_names_check.cmake"
		VERBATIM)
endfunction()
_libjanus_sgl_names_check(janus libjanus "${_libjanus_src_root}")

# OBJECT library for support sources.
add_library(janus_support OBJECT ${LIBJANUS_SUPPORT_SRCS_FULL})
_libjanus_flags(janus_support)
foreach(_dir IN LISTS _libjanus_include_dirs)
	target_include_directories(janus_support PRIVATE "${_libjanus_src_root}/${_dir}")
endforeach()

# Stage objects: copy each support object to its stem name (janus-crt0.o, init.o), as libjanus's specs
# files expect. The start file is janus-crt0.o, not crt0.o (#191): the stage installs into the toolchain's
# sh2eb-elf/lib, where picolibc's crt0.o is.
set(_stage_outputs "")
foreach(_src IN LISTS LIBJANUS_SUPPORT_SRCS_FULL)
	get_filename_component(_stem "${_src}" NAME_WE)
	list(APPEND _stage_outputs "${SATURN_JANUS_STAGE_BUILT}/${_stem}.o")
endforeach()

add_custom_command(
	OUTPUT ${_stage_outputs}
	COMMAND "${CMAKE_COMMAND}"
		"-DOBJECTS=$<TARGET_OBJECTS:janus_support>"
		"-DDEST=${SATURN_JANUS_STAGE_BUILT}"
		-P "${CMAKE_CURRENT_LIST_DIR}/libjanus_stage_objects.cmake"
	DEPENDS $<TARGET_OBJECTS:janus_support>
	# No COMMAND_EXPAND_LISTS: it would split "-DOBJECTS=a;b;c" into three arguments, and cmake -P would
	# get only the first object (janus-crt0), leaving init.o out of the stage.
	VERBATIM
)
add_custom_target(janus_stage ALL DEPENDS ${_stage_outputs})
add_dependencies(janus_stage janus janus_support)

# Copy link scripts, specs, and headers to the stage at configure time.
# What this configure staged, for the prunes below (#801, #815): the headers under include/, and the linker scripts and
# specs files in lib/ and lib/ldscripts/. Global properties: the optional libraries stage theirs from inside a function.
set_property(GLOBAL PROPERTY LIBJANUS_STAGED_HEADERS "")
set_property(GLOBAL PROPERTY LIBJANUS_STAGED_LINK_FILES "")

# A file of LDSCRIPTS or SPECS into the stage's lib/ldscripts/ or lib/, under its own name. A SPECS list may name a
# linker script too (libsgl's sgl.x). In lib/ the prune looks at *.specs and *.x only, the rest there being the build's.
function(_libjanus_stage_link_file source folder)
	get_filename_component(_name "${source}" NAME)
	set(_dst "${SATURN_JANUS_STAGE}/${folder}/${_name}")
	file(COPY_FILE "${source}" "${_dst}" ONLY_IF_DIFFERENT)
	set_property(GLOBAL APPEND PROPERTY LIBJANUS_STAGED_LINK_FILES "${_dst}")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
endfunction()

file(MAKE_DIRECTORY "${SATURN_JANUS_STAGE}/lib/ldscripts")
foreach(_script IN LISTS LIBJANUS_LDSCRIPTS)
	_libjanus_stage_link_file("${_libjanus_src_root}/${_script}" lib/ldscripts)
endforeach()

foreach(_spec IN LISTS LIBJANUS_SPECS)
	_libjanus_stage_link_file("${_libjanus_src_root}/${_spec}" lib)
endforeach()

# A library's INSTALL_HEADER_FILES into the stage's include/, as env.mk's install rule puts them.
function(_libjanus_stage_headers src_root entries)
	foreach(_entry IN LISTS entries)
		string(REPLACE ":" ";" _fields "${_entry}")
		list(LENGTH _fields _nfields)
		if(NOT _nfields EQUAL 3)
			message(FATAL_ERROR "libjanus: invalid INSTALL_HEADER_FILES entry '${_entry}': expected three ':'-separated fields")
		endif()
		list(GET _fields 0 _srcdir)
		list(GET _fields 1 _file)
		list(GET _fields 2 _destdir)
		set(_src_path "${src_root}/${_srcdir}${_file}")
		set(_dst_path "${SATURN_JANUS_STAGE}/include/${_destdir}${_file}")
		# env.mk installs to include/$3/$2 after mkdir -p "$(@D)": the file field may carry a folder
		# (dram-cart/map.h), so the folder made is the destination file's, not destdir.
		get_filename_component(_dst_dir "${_dst_path}" DIRECTORY)
		file(MAKE_DIRECTORY "${_dst_dir}")
		file(COPY_FILE "${_src_path}" "${_dst_path}" ONLY_IF_DIFFERENT)
		set_property(GLOBAL APPEND PROPERTY LIBJANUS_STAGED_HEADERS "${_dst_path}")
		# In its normal form (a "./" folder field, libbcl's), as sdk/CMakeLists.txt names the host tools' files (#736).
		cmake_path(SET _src_dep NORMALIZE "${_src_path}")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_src_dep}")
	endforeach()
endfunction()
_libjanus_stage_headers("${_libjanus_src_root}" "${LIBJANUS_INSTALL_HEADER_FILES}")

# Janus's own header for clangd (#32), beside libjanus's intellisense.h, which it complements: a
# project's .clangd includes both by name, so they have to be on the include path the build already gives.
file(COPY_FILE "${CMAKE_CURRENT_LIST_DIR}/janus-clangd.h" "${SATURN_JANUS_STAGE}/include/janus-clangd.h" ONLY_IF_DIFFERENT)
set_property(GLOBAL APPEND PROPERTY LIBJANUS_STAGED_HEADERS "${SATURN_JANUS_STAGE}/include/janus-clangd.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/janus-clangd.h")

# The optional libraries (#71): libyaul's PROJECTS (sdk/janus/Makefile) after libjanus, read from the
# Makefile itself so the list is never copied by hand. Each one is built as library_base.mk builds it:
# its own build-files.mk, libjanus's flags (env.mk's, the same macro), its own folder and then libjanus's
# include folders (env.mk's SHARED_INCLUDE_DIRS); its archive and headers go to the stage, where
# library_base.mk's install puts them. A program asks for them by name: saturn_add_disc's LIBRARIES.
set(_janus_makefile "${LIBJANUS_DIR}/Makefile")
file(READ "${_janus_makefile}" _janus_makefile_text)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_janus_makefile}")
if(NOT _janus_makefile_text MATCHES "PROJECTS:=[ \t]*\\\\\n(([ \t]+[A-Za-z0-9_]+[ \t]*\\\\\n)*[ \t]+[A-Za-z0-9_]+)\n")
	message(FATAL_ERROR "libjanus: no PROJECTS list in ${_janus_makefile}: libyaul's Makefile changed")
endif()
string(REGEX MATCHALL "[A-Za-z0-9_]+" _janus_projects "${CMAKE_MATCH_1}")
list(REMOVE_ITEM _janus_projects libjanus)
# A function, so each library's lists stay its own: libjanus_read_lists sets the LIBJANUS_* lists of its
# caller, and libjanus's (LIBJANUS_IP_FILES among them) are still read after this file.
function(_janus_optional_library project)
	string(REGEX REPLACE "^lib" "" _name "${project}")
	set(_dir "${LIBJANUS_DIR}/${project}")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_dir}/build-files.mk")
	libjanus_read_lists("${_dir}/build-files.mk" "${LIBJANUS_MALLOC_IMPL}")
	list(TRANSFORM LIBJANUS_LIB_SRCS PREPEND "${_dir}/" OUTPUT_VARIABLE _srcs)
	foreach(_src IN LISTS _srcs)
		if(_src MATCHES "\\.sx$")
			set_source_files_properties("${_src}" PROPERTIES LANGUAGE ASM)
		endif()
	endforeach()
	# janus_<name>: a program named tga or menu can't clash with the library's target.
	add_library(janus_${_name} STATIC ${_srcs})
	set_target_properties(janus_${_name} PROPERTIES
		ARCHIVE_OUTPUT_DIRECTORY "${SATURN_JANUS_STAGE_BUILT}"
		OUTPUT_NAME "${_name}")
	_libjanus_flags(janus_${_name})
	set_property(GLOBAL APPEND PROPERTY LIBJANUS_LIBRARY_TARGETS janus_${_name})
	target_include_directories(janus_${_name} PRIVATE "${_dir}")
	foreach(_inc IN LISTS _libjanus_include_dirs)
		target_include_directories(janus_${_name} PRIVATE "${_libjanus_src_root}/${_inc}")
	endforeach()
	# libsgl calls our libraries (#484): libmic3d's rules that are functions of their inputs alone,
	# <mic3d/shade_rules.h> (#580), from libmic3d's folder after libjanus's, so none of its own headers comes first.
	if(_name STREQUAL "sgl")
		target_include_directories(janus_sgl PRIVATE "${LIBJANUS_DIR}/libmic3d")
	endif()
	# libmic3d's texture sets place their textures with liblayer2d's <texture_cache.h> (#700).
	if(_name STREQUAL "mic3d")
		target_include_directories(janus_mic3d PRIVATE "${LIBJANUS_DIR}/liblayer2d")
	endif()
	# libnet's POSIX headers, one of them picolibc's name too, and lwIP's (#47): its base.mk's SHARED_INCLUDE_DIRS.
	if(_name STREQUAL "net")
		target_include_directories(janus_net BEFORE PRIVATE "${_dir}/posix" "${_dir}/port" "${_dir}/lwip/include")
		# lwIP's files are its own, unchanged.
		target_compile_options(janus_net PRIVATE -Wno-duplicated-branches)
	endif()
	_libjanus_stage_headers("${_dir}" "${LIBJANUS_INSTALL_HEADER_FILES}")
	add_dependencies(janus_stage janus_${_name})
	if(NOT _name STREQUAL "sgl")
		_libjanus_sgl_names_check(janus_${_name} ${project} "${_dir}")
	endif()
	# A library's own start files and specs (#269: libsgl's sgl-main.specs, and its start file until #583), staged as
	# libjanus's are: each object by its stem in lib/, each specs file in lib/, where gcc's -B finds them.
	if(LIBJANUS_SUPPORT_SRCS)
		list(TRANSFORM LIBJANUS_SUPPORT_SRCS PREPEND "${_dir}/" OUTPUT_VARIABLE _support)
		foreach(_src IN LISTS _support)
			if(_src MATCHES "\\.sx$")
				set_source_files_properties("${_src}" PROPERTIES LANGUAGE ASM)
			endif()
		endforeach()
		add_library(janus_${_name}_support OBJECT ${_support})
		_libjanus_flags(janus_${_name}_support)
		target_include_directories(janus_${_name}_support PRIVATE "${_dir}")
		foreach(_inc IN LISTS _libjanus_include_dirs)
			target_include_directories(janus_${_name}_support PRIVATE "${_libjanus_src_root}/${_inc}")
		endforeach()
		set(_outputs "")
		foreach(_src IN LISTS _support)
			get_filename_component(_stem "${_src}" NAME_WE)
			list(APPEND _outputs "${SATURN_JANUS_STAGE_BUILT}/${_stem}.o")
		endforeach()
		add_custom_command(
			OUTPUT ${_outputs}
			COMMAND "${CMAKE_COMMAND}"
				"-DOBJECTS=$<TARGET_OBJECTS:janus_${_name}_support>"
				"-DDEST=${SATURN_JANUS_STAGE_BUILT}"
				-P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/libjanus_stage_objects.cmake"
			DEPENDS $<TARGET_OBJECTS:janus_${_name}_support>
			VERBATIM
		)
		add_custom_target(janus_${_name}_stage DEPENDS ${_outputs})
		add_dependencies(janus_${_name} janus_${_name}_stage)
	endif()
	foreach(_spec IN LISTS LIBJANUS_SPECS)
		_libjanus_stage_link_file("${_dir}/${_spec}" lib)
	endforeach()
endfunction()
foreach(_project IN LISTS _janus_projects)
	_janus_optional_library(${_project})
endforeach()

# Each library again for a program that asks for them without the words of their asserts, or without the asserts
# (saturn_add_disc's ASSERTS, #1149): the same sources, includes and flags, and after them
#   quiet: -D__ASSERT_QUIET, picolibc's assert() calls __assert_no_args(), which stops with the caller's address;
#   none:  -UDEBUG -DNDEBUG, as LIBJANUS_DEBUG_RELEASE=0 builds them, but for the sources below, built as quiet.
# Nothing in the sources says which way an assert goes, so a new one is covered as it is. They are archives of the same names in
# lib/asserts-<variant>/, which the program's link searches first, so the start files and specs are lib/'s. Libraries
# built again, and not a constant the program's LTO reads: a constant would be a load and a branch in each assert when
# the library is compiled, before its value is known, and nothing would hold the default program to the same bytes;
# and a program linked without LTO would keep the words.
# The sources whose asserts check a value from outside the program, a file of the disc: they keep checking in all three
# (sdk/README.md, "The libraries' asserts"). Whole files, so no assert in them is rewritten: cdfs.c (the volume
# descriptor, the directory records, how deep the folders go), music.c and sound.c (a song and a sound as loaded).
set(_libjanus_assert_data "(/kernel/fs/cd/cdfs\\.c|/libgame2d/(\\./)?music\\.c|/libgame2d/(\\./)?sound\\.c)$")
function(_libjanus_assert_variant target variant)
	get_target_property(_sources ${target} SOURCES)
	get_target_property(_includes ${target} INCLUDE_DIRECTORIES)
	get_target_property(_options ${target} COMPILE_OPTIONS)
	get_target_property(_name ${target} OUTPUT_NAME)
	set(_clone ${target}_asserts_${variant})
	set(_data "")
	if(variant STREQUAL "none")
		set(_data ${_sources})
		list(FILTER _data INCLUDE REGEX "${_libjanus_assert_data}")
		list(FILTER _sources EXCLUDE REGEX "${_libjanus_assert_data}")
	endif()
	add_library(${_clone} STATIC ${_sources})
	set_target_properties(${_clone} PROPERTIES
		ARCHIVE_OUTPUT_DIRECTORY "${SATURN_JANUS_STAGE_BUILT}/asserts-${variant}"
		OUTPUT_NAME "${_name}")
	target_include_directories(${_clone} PRIVATE "${_includes}")
	target_compile_options(${_clone} PRIVATE "${_options}" ${ARGN})
	if(_data)
		set_property(GLOBAL APPEND PROPERTY LIBJANUS_ASSERT_DATA_SOURCES ${_data})
		add_library(${_clone}_data OBJECT ${_data})
		target_include_directories(${_clone}_data PRIVATE "${_includes}")
		target_compile_options(${_clone}_data PRIVATE "${_options}" -D__ASSERT_QUIET)
		target_sources(${_clone} PRIVATE $<TARGET_OBJECTS:${_clone}_data>)
	endif()
	add_dependencies(janus_stage ${_clone})
endfunction()
# libjanus's own are janus_asserts_quiet and janus_asserts_none, an optional library's janus_<name>_asserts_<variant>: a
# program depends on those of the libraries it links (saturn.cmake).
get_property(_janus_libraries GLOBAL PROPERTY LIBJANUS_LIBRARY_TARGETS)
foreach(_library IN LISTS _janus_libraries)
	_libjanus_assert_variant(${_library} quiet -D__ASSERT_QUIET)
	_libjanus_assert_variant(${_library} none -UDEBUG -DNDEBUG)
endforeach()
# A renamed source would lose its checks without a word.
get_property(_data_sources GLOBAL PROPERTY LIBJANUS_ASSERT_DATA_SOURCES)
list(LENGTH _data_sources _data_count)
if(NOT _data_count EQUAL 3)
	message(FATAL_ERROR "libjanus: ${_data_count} of the 3 sources whose asserts stay without asserts were found")
endif()

# The stage holds the headers, linker scripts and specs files the lists name and no others (#801, #815). They are
# copied above at configure, and a copy stayed after its entry left its list: a build folder configured again kept the
# file in the stage, and the install, which takes the stage's whole folder, put it in Janus (#783: mm/pagep.h). What
# this configure didn't stage is taken out. The files that stay are not touched: ONLY_IF_DIFFERENT above kept their
# dates, and a date moved would build every program that reads them again. Paths compare without case: Windows and macOS
# don't tell the case apart, and the stage's copy keeps the spelling it was first staged with.
# out: the files of present (a glob of the stage) that the global property staged doesn't name, in their normal form.
function(_libjanus_stage_unstaged staged present out)
	get_property(_staged GLOBAL PROPERTY ${staged})
	set(_wanted "")
	foreach(_path IN LISTS _staged)
		cmake_path(SET _path NORMALIZE "${_path}")
		string(TOLOWER "${_path}" _path)
		list(APPEND _wanted "${_path}")
	endforeach()
	set(_unstaged "")
	foreach(_file IN LISTS present)
		cmake_path(SET _path NORMALIZE "${_file}")
		string(TOLOWER "${_path}" _key)
		if(NOT _key IN_LIST _wanted)
			list(APPEND _unstaged "${_path}")
		endif()
	endforeach()
	set(${out} "${_unstaged}" PARENT_SCOPE)
endfunction()

# include/, and the folders that leaves empty, up to include/.
function(_libjanus_stage_prune_headers)
	set(_include "${SATURN_JANUS_STAGE}/include")
	cmake_path(SET _include NORMALIZE "${_include}")
	file(GLOB_RECURSE _present LIST_DIRECTORIES false "${_include}/*")
	_libjanus_stage_unstaged(LIBJANUS_STAGED_HEADERS "${_present}" _stale)
	foreach(_path IN LISTS _stale)
		file(REMOVE "${_path}")
		message(STATUS "libjanus: ${_path} is in no INSTALL_HEADER_FILES: taken out of the stage")
		cmake_path(GET _path PARENT_PATH _dir)
		while(NOT _dir STREQUAL _include)
			# Never above include/: the glob found the file there, so this holds, and stops a loop that would
			# otherwise climb to the drive's root if it didn't.
			cmake_path(IS_PREFIX _include "${_dir}" NORMALIZE _below)
			if(NOT _below)
				break()
			endif()
			file(GLOB _inside "${_dir}/*")
			if(_inside)
				break()
			endif()
			file(REMOVE_RECURSE "${_dir}")
			cmake_path(GET _dir PARENT_PATH _dir)
		endwhile()
	endforeach()
endfunction()
_libjanus_stage_prune_headers()

# lib/ also holds the archives and start objects, which the build makes there: only *.specs and *.x are looked at, and
# every file of lib/ldscripts/.
function(_libjanus_stage_prune_link_files)
	set(_lib "${SATURN_JANUS_STAGE}/lib")
	file(GLOB _present LIST_DIRECTORIES false "${_lib}/*.specs" "${_lib}/*.x" "${_lib}/ldscripts/*")
	_libjanus_stage_unstaged(LIBJANUS_STAGED_LINK_FILES "${_present}" _stale)
	foreach(_path IN LISTS _stale)
		file(REMOVE "${_path}")
		message(STATUS "libjanus: ${_path} is in no LDSCRIPTS or SPECS list: taken out of the stage")
	endforeach()
endfunction()
_libjanus_stage_prune_link_files()
