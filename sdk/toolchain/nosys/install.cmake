# Name:         install.cmake
# Description:  The toolchain build's last step (#247): builds libnosys-saturn.a from _exit.c and installs it with
#               nosys.specs into the sh2eb-elf toolchain's library folder, then checks a program links with them.
# Version:      0.1.0
# Created:      28-11-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos
#
#     cmake [-DSATURN_TOOLCHAIN=<toolchain>] [-DBUILD_DIR=<folder>] -P sdk/toolchain/nosys/install.cmake
#
# SATURN_TOOLCHAIN is the folder with bin/sh2eb-elf-gcc, by default where the crosstool-ng configuration installs it
# (~/.local/x-tools/sh2eb-elf, %USERPROFILE% on Windows), as sdk/cmake/sh2eb-elf.cmake looks for it. BUILD_DIR is
# where the object, the archive and the check's programs go (build/toolchain/nosys under the current folder). CMake
# alone, no shell, so the same step runs on the three platforms (sdk/toolchain/README.md).
#
# The files go into <toolchain>/sh2eb-elf/lib: the folder gcc looks in for a -specs file by name (its startfile
# prefix, $tooldir/lib) and ld for a -l library, and the default multilib's folder (-print-multi-lib: ".", the
# -m2 -mb that SaturnRingLib links with). The SH-1's multilib (m1, #463) gets no copy of its own: an -m1 link that
# asked for the specs would take this -m2 object. The archive is written without dates or owners (ar's D), so the
# same toolchain gives the same bytes on every host.

cmake_minimum_required(VERSION 3.21)

set(_here "${CMAKE_CURRENT_LIST_DIR}")

if(NOT DEFINED SATURN_TOOLCHAIN)
	if(DEFINED ENV{SATURN_TOOLCHAIN})
		set(SATURN_TOOLCHAIN "$ENV{SATURN_TOOLCHAIN}")
	elseif(CMAKE_HOST_WIN32)
		set(SATURN_TOOLCHAIN "$ENV{USERPROFILE}/.local/x-tools/sh2eb-elf")
	else()
		set(SATURN_TOOLCHAIN "$ENV{HOME}/.local/x-tools/sh2eb-elf")
	endif()
endif()
file(TO_CMAKE_PATH "${SATURN_TOOLCHAIN}" SATURN_TOOLCHAIN)
if(NOT DEFINED BUILD_DIR)
	set(BUILD_DIR "${CMAKE_BINARY_DIR}/build/toolchain/nosys")
endif()
file(TO_CMAKE_PATH "${BUILD_DIR}" BUILD_DIR)

set(_exe "")
if(CMAKE_HOST_WIN32)
	set(_exe ".exe")
endif()
set(_cc "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-gcc${_exe}")
set(_ar "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-ar${_exe}")
set(_nm "${SATURN_TOOLCHAIN}/bin/sh2eb-elf-nm${_exe}")
set(_lib_dir "${SATURN_TOOLCHAIN}/sh2eb-elf/lib")
foreach(_tool IN ITEMS _cc _ar _nm)
	if(NOT EXISTS "${${_tool}}")
		message(FATAL_ERROR "nosys: no ${${_tool}}; SATURN_TOOLCHAIN is the folder with bin/sh2eb-elf-gcc")
	endif()
endforeach()
if(NOT IS_DIRECTORY "${_lib_dir}")
	message(FATAL_ERROR "nosys: no ${_lib_dir}")
endif()

file(MAKE_DIRECTORY "${BUILD_DIR}")

function(_nosys_run what)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
	if(NOT _rc EQUAL 0)
		message(FATAL_ERROR "nosys: ${what} failed:\n${_out}")
	endif()
endfunction()

# The library: one member, _exit. No -g: no build path goes into the archive.
_nosys_run("compiling _exit.c" "${_cc}" -m2 -mb -O2 -std=c11 -ffreestanding -Wall -Wextra -Werror
	-c "${_here}/_exit.c" -o "${BUILD_DIR}/_exit.o")
file(REMOVE "${BUILD_DIR}/libnosys-saturn.a")
_nosys_run("archiving" "${_ar}" rcsD "${BUILD_DIR}/libnosys-saturn.a" "${BUILD_DIR}/_exit.o")

file(COPY_FILE "${BUILD_DIR}/libnosys-saturn.a" "${_lib_dir}/libnosys-saturn.a")
file(COPY_FILE "${_here}/nosys.specs" "${_lib_dir}/nosys.specs")
message(STATUS "nosys: installed nosys.specs and libnosys-saturn.a into ${_lib_dir}")

# The check: a program that reaches _exit only through picolibc's abort, linked as SaturnRingLib links (-m2
# -nostartfiles, its entry ___Start, -specs=nosys.specs). The control is the same link without the specs, which
# must fail on __exit: without it, a link that passes would not show the specs did anything.
file(WRITE "${BUILD_DIR}/check.c" "#include <stdlib.h>\nvoid __Start(void) { abort(); }\n")
_nosys_run("compiling the check" "${_cc}" -m2 -O2 -c "${BUILD_DIR}/check.c" -o "${BUILD_DIR}/check.o")
set(_link "${_cc}" -m2 -nostartfiles -Xlinker -e -Xlinker ___Start "${BUILD_DIR}/check.o")
execute_process(COMMAND ${_link} -o "${BUILD_DIR}/check-control.elf" RESULT_VARIABLE _rc
	OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(_rc EQUAL 0 OR NOT _out MATCHES "undefined reference to `__exit'")
	message(FATAL_ERROR "nosys: the control (no -specs=nosys.specs) should fail on __exit and didn't:\n${_out}")
endif()
_nosys_run("linking the check with -specs=nosys.specs" ${_link} -specs=nosys.specs -o "${BUILD_DIR}/check.elf")
execute_process(COMMAND "${_nm}" "${BUILD_DIR}/check.elf" OUTPUT_VARIABLE _syms RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0 OR NOT _syms MATCHES "[0-9a-f]+ T __exit\n")
	message(FATAL_ERROR "nosys: the check's program has no __exit of its own:\n${_syms}")
endif()
message(STATUS "nosys: ok, abort links with -specs=nosys.specs and fails without it")
