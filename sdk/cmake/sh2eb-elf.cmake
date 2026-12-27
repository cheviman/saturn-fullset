# Name:         sh2eb-elf.cmake
# Description:  CMake toolchain file for the Saturn's SH-2: the sh2eb-elf GCC built from
#               janus-build-scripts' crosstool-ng configuration (sdk/toolchain/README.md).
# Version:      0.1.2
# Created:      17-11-2026
# Modified:     27-12-2026 (0.1.2: a CMake made for MSYS or Cygwin is refused, #1098), 21-12-2026 (0.1.1: the Ninja of the package, #20), 18-11-2026
# Author:       Sebastian Toyos

# Usage: cmake -B build -G Ninja --toolchain sdk/cmake/sh2eb-elf.cmake
# The toolchain is looked for in SATURN_TOOLCHAIN (a CMake variable or an environment variable); in an
# installed Janus, then in the folder Janus is installed in, as libyaul installs itself into the
# toolchain's; and by default where janus-build-scripts' crosstool-ng configuration installs it
# (CT_PREFIX_DIR): ~/.local/x-tools/sh2eb-elf.

# A CMake made for MSYS or Cygwin (devkitPro's is the first in Git Bash) takes the ':' of D:/ for a list's separator and
# looks for programs without .exe, so what it says of the toolchain below is wrong (#1098). Before anything goes in the cache;
# CMake still writes its own paths there as it stops, over a folder that worked too: hence the message's last sentence.
if(CMAKE_HOST_SYSTEM_NAME MATCHES "^(MSYS|CYGWIN)")
	message(FATAL_ERROR "This CMake is made for ${CMAKE_HOST_SYSTEM_NAME} and can't build for the Saturn: ${CMAKE_COMMAND}\n"
		"Use the native CMake for Windows, by its full path or first on PATH: https://cmake.org/download, or the one in "
		"Janus's package (bin/cmake.exe). Then delete CMakeCache.txt in the build folder, or use a new one: this run has "
		"left its own paths there.")
endif()

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR sh2)

# Installed, this file is <prefix>/share/janus/cmake/sh2eb-elf.cmake, beside JanusConfig.cmake; in the
# repository nothing sits beside it, so the repository's build never picks an install by accident.
set(_saturn_janus_prefix "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/JanusConfig.cmake")
	get_filename_component(_saturn_janus_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
	set(Janus_DIR "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "The installed Janus that this toolchain file belongs to")
endif()

if(CMAKE_HOST_WIN32)
	set(_saturn_exe ".exe")
else()
	set(_saturn_exe "")
endif()

if(NOT SATURN_TOOLCHAIN)
	if(DEFINED ENV{SATURN_TOOLCHAIN})
		set(SATURN_TOOLCHAIN "$ENV{SATURN_TOOLCHAIN}")
	elseif(_saturn_janus_prefix AND EXISTS "${_saturn_janus_prefix}/bin/sh2eb-elf-gcc${_saturn_exe}")
		set(SATURN_TOOLCHAIN "${_saturn_janus_prefix}")
	elseif(DEFINED ENV{HOME})
		set(SATURN_TOOLCHAIN "$ENV{HOME}/.local/x-tools/sh2eb-elf")
	else()
		set(SATURN_TOOLCHAIN "$ENV{USERPROFILE}/.local/x-tools/sh2eb-elf")
	endif()
endif()
file(TO_CMAKE_PATH "${SATURN_TOOLCHAIN}" SATURN_TOOLCHAIN)
set(SATURN_TOOLCHAIN "${SATURN_TOOLCHAIN}" CACHE PATH "The sh2eb-elf toolchain's root: its bin/ holds sh2eb-elf-gcc")
# try_compile runs in its own project: it has to see the same toolchain.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES SATURN_TOOLCHAIN)

# The package's own Ninja (#20): with the package's cmake run by its full path, as an editor's task does, bin/ may not
# be on the PATH, and CMake looks for Ninja only there. CMake reads this file before it looks. A CMAKE_MAKE_PROGRAM
# given, or already in the build folder's cache, stays.
if(_saturn_janus_prefix AND CMAKE_GENERATOR MATCHES "Ninja" AND NOT CMAKE_MAKE_PROGRAM
		AND EXISTS "${_saturn_janus_prefix}/bin/ninja${_saturn_exe}")
	set(CMAKE_MAKE_PROGRAM "${_saturn_janus_prefix}/bin/ninja${_saturn_exe}" CACHE FILEPATH "The Ninja in Janus's package")
endif()

set(_saturn_prefix "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-")

if(NOT EXISTS "${_saturn_prefix}gcc${_saturn_exe}")
	message(FATAL_ERROR "No sh2eb-elf-gcc in ${SATURN_TOOLCHAIN}/bin. Build the toolchain "
		"(sdk/toolchain/README.md) or point SATURN_TOOLCHAIN at it.")
endif()

set(CMAKE_C_COMPILER   "${_saturn_prefix}gcc${_saturn_exe}")
set(CMAKE_CXX_COMPILER "${_saturn_prefix}g++${_saturn_exe}")
# The .sx files are assembly that goes through the C preprocessor: GCC's driver handles them.
set(CMAKE_ASM_COMPILER "${_saturn_prefix}gcc${_saturn_exe}")
# gcc-ar and gcc-ranlib, not ar: libjanus's objects carry LTO bytecode (-flto -ffat-lto-objects),
# and the plain ar can't index it (libjanus's env.mk uses gcc-ar for the same reason).
set(CMAKE_AR      "${_saturn_prefix}gcc-ar${_saturn_exe}"     CACHE FILEPATH "")
set(CMAKE_RANLIB  "${_saturn_prefix}gcc-ranlib${_saturn_exe}" CACHE FILEPATH "")
set(CMAKE_NM      "${_saturn_prefix}gcc-nm${_saturn_exe}"     CACHE FILEPATH "")
set(CMAKE_OBJCOPY "${_saturn_prefix}objcopy${_saturn_exe}"    CACHE FILEPATH "")
set(CMAKE_OBJDUMP "${_saturn_prefix}objdump${_saturn_exe}"    CACHE FILEPATH "")

# There is no crt0 or link script until libjanus is built: CMake's compiler checks build a
# static library instead of linking a program.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Programs (the host tools) come from the host; libraries and headers only from the toolchain.
set(CMAKE_FIND_ROOT_PATH "${SATURN_TOOLCHAIN}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
