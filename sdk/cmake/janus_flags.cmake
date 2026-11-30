# Name:         janus_flags.cmake
# Description:  libjanus's compile flags (env.mk), shared by libjanus's build and by every program, in the
#               repository's build and in an installed Janus.
# Version:      0.2.0
# Created:      18-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# One file for both builds because a program built against an installed Janus has to come out byte for
# byte as the same program built in the repository: the flags can't be written twice.

include_guard(GLOBAL)

# CMake's per-config defaults (e.g. -O3 -DNDEBUG for Release) would conflict with
# libjanus's own flags; NDEBUG in particular disables libjanus's asserts, so it goes only where DEBUG
# doesn't (libjanus.cmake, janus-assert.specs).
foreach(_lang C CXX ASM)
	foreach(_config RELEASE RELWITHDEBINFO MINSIZEREL DEBUG)
		set(CMAKE_${_lang}_FLAGS_${_config} "" CACHE STRING "" FORCE)
		set(CMAKE_${_lang}_FLAGS_${_config} "")
	endforeach()
endforeach()

# Flags from env.mk. No -ffreestanding: the C library is picolibc's, a hosted one, and libstdc++'s headers
# refuse a freestanding compile ("This header is not available in freestanding mode", #48). -std=c11 and
# -std=c++17 define __STRICT_ANSI__, under which picolibc's headers hide what isn't ISO C (strdup, strlcpy,
# strtok_r, memalign...), all of which libyaul's own headers gave: _DEFAULT_SOURCE shows them again.
# No -ffast-math (env.mk's, and janus.specs' cc1, had it): under -ffinite-math-only GCC folds isnan() and
# isinf() to 0, and cJSON's own suite failed on it (#48, step 5); the SH-2 has no FPU, so every float is a
# libgcc call either way, and no program the SDK builds changed without it (docs/decisions.md).
set(LIBJANUS_FLAGS_SHARED
	-D_DEFAULT_SOURCE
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
# too (saturn.cmake) and make gives a program none; libjanus.cmake adds it, or -DNDEBUG, to libjanus's own
# compile (LIBJANUS_DEBUG_RELEASE, #103). A program's NDEBUG is janus-assert.specs': unless it defines DEBUG (#48).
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

# The log's threshold (#26) as a compile flag, in <out>: `level` is one of sys/log.h's, in lower case, and empty is
# the default, `debug` in Debug and `warn` in any other build. Always on the command line, not left to log.h's own
# default, which goes by DEBUG: libjanus's Release defines DEBUG to keep its asserts (#103), which are kept apart from
# the log. <what> names what is being built in the error.
function(janus_log_level_flag out what level)
	set(_levels error warn info debug trace)
	if(level STREQUAL "")
		set(_value "$<IF:$<CONFIG:Debug>,LOG_LEVEL_DEBUG,LOG_LEVEL_WARN>")
	elseif(level IN_LIST _levels)
		string(TOUPPER "LOG_LEVEL_${level}" _value)
	else()
		list(JOIN _levels ", " _names)
		message(FATAL_ERROR "${what}: the log level is '${level}', not one of ${_names}")
	endif()
	set(${out} "-DJANUS_LOG_LEVEL=${_value}" PARENT_SCOPE)
endfunction()
