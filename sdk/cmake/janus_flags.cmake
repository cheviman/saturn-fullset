# Name:         janus_flags.cmake
# Description:  libjanus's compile flags (env.mk), shared by libjanus's build and by every program, in the
#               repository's build and in an installed Janus.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

# One file for both builds because a program built against an installed Janus has to come out byte for
# byte as the same program built in the repository: the flags can't be written twice.

include_guard(GLOBAL)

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

# env.mk's SH_CFLAGS_shared_release. Its -DDEBUG under DEBUG_RELEASE=1 is not here: programs take this list
# too (saturn.cmake) and make gives a program none; libjanus.cmake adds it to libjanus's own compile
# (LIBJANUS_DEBUG_RELEASE, #103).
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
