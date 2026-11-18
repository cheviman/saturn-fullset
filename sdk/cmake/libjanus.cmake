# Name:         libjanus.cmake
# Description:  Builds libjanus with CMake alone, as its GNU make build does, and stages it as libjanus installs itself.
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     18-11-2026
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

# CMake's per-config defaults (e.g. -O3 -DNDEBUG for Release) would conflict with
# libjanus's own flags; NDEBUG in particular disables libjanus's asserts.
foreach(_lang C CXX ASM)
	foreach(_config RELEASE RELWITHDEBINFO MINSIZEREL DEBUG)
		set(CMAKE_${_lang}_FLAGS_${_config} "" CACHE STRING "" FORCE)
		set(CMAKE_${_lang}_FLAGS_${_config} "")
	endforeach()
endforeach()

# Flags from env.mk.
set(LIBJANUS_FLAGS_SHARED
	-flto
	-ffat-lto-objects
	-ffunction-sections
	-fdata-sections
	-Wall
	-Wduplicated-branches
	-Wduplicated-cond
	-Wextra
	-Winit-self
	-Wmissing-include-dirs
	-Wno-format
	-Wnull-dereference
	-Wshadow
	-Wunused
	-fdelete-null-pointer-checks
	-ffast-math
	-ffreestanding
	-fmerge-all-constants
	-fstrict-aliasing
	-pedantic
	-s
)
if(LIBJANUS_MALLOC_IMPL STREQUAL "tlsf")
	list(APPEND LIBJANUS_FLAGS_SHARED -DMALLOC_IMPL_TLSF)
endif()

set(LIBJANUS_FLAGS_C
	-std=c11
	-Wbad-function-cast
	-Wfatal-errors
)

set(LIBJANUS_FLAGS_CXX
	-std=c++17
	-fno-exceptions
	-fno-rtti
	-fno-unwind-tables
	-fno-asynchronous-unwind-tables
	-fno-threadsafe-statics
	-fno-use-cxa-atexit
)

set(LIBJANUS_FLAGS_RELEASE
	-O2
	-g
	-fomit-frame-pointer
	-fno-unwind-tables
	-fno-asynchronous-unwind-tables
)

set(LIBJANUS_FLAGS_DEBUG
	-Og
	-g
	-DDEBUG
)

# Helper: apply libjanus's flags to a target.
# env.mk compiles .sx with the C flags, so C and ASM share the same set.
function(_libjanus_flags target)
	target_compile_options(${target} PRIVATE
		"${LIBJANUS_FLAGS_SHARED}"
		"$<$<COMPILE_LANGUAGE:C,ASM>:${LIBJANUS_FLAGS_C}>"
		"$<$<COMPILE_LANGUAGE:CXX>:${LIBJANUS_FLAGS_CXX}>"
		"$<IF:$<CONFIG:Debug>,${LIBJANUS_FLAGS_DEBUG},${LIBJANUS_FLAGS_RELEASE}>"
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
	gamemath
	scu
	scu/bus/a/cs0/arp
	scu/bus/a/cs0/dram-cart
	scu/bus/a/cs0/flash
	scu/bus/a/cs0/usb-cart
	scu/bus/a/cs2/cd-block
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

# Static library target.
add_library(janus STATIC ${LIBJANUS_LIB_SRCS_FULL})
set_target_properties(janus PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${SATURN_JANUS_STAGE}/lib"
	OUTPUT_NAME "janus"
)
_libjanus_flags(janus)
foreach(_dir IN LISTS _libjanus_include_dirs)
	target_include_directories(janus PRIVATE "${_libjanus_src_root}/${_dir}")
endforeach()
add_library(janus::janus ALIAS janus)

# OBJECT library for support sources.
add_library(janus_support OBJECT ${LIBJANUS_SUPPORT_SRCS_FULL})
_libjanus_flags(janus_support)
foreach(_dir IN LISTS _libjanus_include_dirs)
	target_include_directories(janus_support PRIVATE "${_libjanus_src_root}/${_dir}")
endforeach()

# Stage objects: copy each support object to its stem name (crt0.o, init.o, c++-support.o),
# as libjanus's specs files expect.
set(_stage_outputs "")
foreach(_src IN LISTS LIBJANUS_SUPPORT_SRCS_FULL)
	get_filename_component(_stem "${_src}" NAME_WE)
	list(APPEND _stage_outputs "${SATURN_JANUS_STAGE}/lib/${_stem}.o")
endforeach()

add_custom_command(
	OUTPUT ${_stage_outputs}
	COMMAND "${CMAKE_COMMAND}"
		"-DOBJECTS=$<TARGET_OBJECTS:janus_support>"
		"-DDEST=${SATURN_JANUS_STAGE}/lib"
		-P "${CMAKE_CURRENT_LIST_DIR}/libjanus_stage_objects.cmake"
	DEPENDS $<TARGET_OBJECTS:janus_support>
	# No COMMAND_EXPAND_LISTS: it would split "-DOBJECTS=a;b;c" into three arguments, and cmake -P would
	# get only the first object (crt0), leaving init.o and c++-support.o out of the stage.
	VERBATIM
)
add_custom_target(janus_stage ALL DEPENDS ${_stage_outputs})
add_dependencies(janus_stage janus janus_support)

# Copy link scripts, specs, and headers to the stage at configure time.
file(MAKE_DIRECTORY "${SATURN_JANUS_STAGE}/lib/ldscripts")
foreach(_script IN LISTS LIBJANUS_LDSCRIPTS)
	get_filename_component(_script_name "${_script}" NAME)
	file(COPY_FILE "${_libjanus_src_root}/${_script}" "${SATURN_JANUS_STAGE}/lib/ldscripts/${_script_name}" ONLY_IF_DIFFERENT)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libjanus_src_root}/${_script}")
endforeach()

foreach(_spec IN LISTS LIBJANUS_SPECS)
	get_filename_component(_spec_name "${_spec}" NAME)
	file(COPY_FILE "${_libjanus_src_root}/${_spec}" "${SATURN_JANUS_STAGE}/lib/${_spec_name}" ONLY_IF_DIFFERENT)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libjanus_src_root}/${_spec}")
endforeach()

foreach(_entry IN LISTS LIBJANUS_INSTALL_HEADER_FILES)
	string(REPLACE ":" ";" _fields "${_entry}")
	list(LENGTH _fields _nfields)
	if(NOT _nfields EQUAL 3)
		message(FATAL_ERROR "libjanus: invalid INSTALL_HEADER_FILES entry '${_entry}': expected three ':'-separated fields")
	endif()
	list(GET _fields 0 _srcdir)
	list(GET _fields 1 _file)
	list(GET _fields 2 _destdir)
	set(_src_path "${_libjanus_src_root}/${_srcdir}${_file}")
	set(_dst_path "${SATURN_JANUS_STAGE}/include/${_destdir}${_file}")
	# env.mk installs to include/$3/$2 after mkdir -p "$(@D)": the file field may carry a folder
	# (dram-cart/map.h), so the folder made is the destination file's, not destdir.
	get_filename_component(_dst_dir "${_dst_path}" DIRECTORY)
	file(MAKE_DIRECTORY "${_dst_dir}")
	file(COPY_FILE "${_src_path}" "${_dst_path}" ONLY_IF_DIFFERENT)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_src_path}")
endforeach()
