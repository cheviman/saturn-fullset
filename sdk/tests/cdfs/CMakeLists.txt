# Name:         CMakeLists.txt
# Description:  cdfs_test: Janus's CD file system (cdfs.c) built for the PC, to check the primary volume
#               descriptor's identifier is compared to "CD001" and not to a 6-byte string that always
#               differs (#187), and that its walk lists long names and a sector filled to its last byte
#               (#248).
# Version:      0.2.0
# Created:      26-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/cdfs -B build/cdfs
#   cmake --build build/cdfs --config Release
#   ctest --test-dir build/cdfs -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(cdfs_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds cdfs.c and the cdfs/ headers. A cache variable so the same test measures another
# copy of the file system (libyaul's) without touching the tree.
set(CDFS_DIR "${LIBJANUS}/kernel/fs/cd" CACHE PATH "folder with the cdfs.c the test builds")

# A byte-for-byte copy in the build folder, as tests/vdp2 builds its setters: configure_file copies again
# whenever the source changes. Its quoted includes, cdfs-internal.h and cdfs.h, are the real ones (CDFS_DIR is
# on the path); its <cd-block.h> and <scu/map.h> are host/'s, found first.
configure_file("${CDFS_DIR}/cdfs.c" "${CMAKE_CURRENT_BINARY_DIR}/measured/cdfs.c" COPYONLY)

add_executable(cdfs_test cdfs_test.c "${CMAKE_CURRENT_BINARY_DIR}/measured/cdfs.c")
# host/ first: its assert.h, cd-block.h and scu/map.h stand in for the C library's and the SH-2's. ../mm/host gives the sys/cdefs.h
# every Janus header needs. The libjanus folders give the real cdfs.h and cdfs-internal.h. Janus's libc
# folder is never on the path, so stdio.h, stdlib.h and string.h are the host's.
target_include_directories(cdfs_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${CDFS_DIR}"
	"${LIBJANUS}/kernel"
	"${LIBJANUS}/gamemath")
if(MSVC)
	target_compile_definitions(cdfs_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(cdfs_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(cdfs_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(cdfs_test PRIVATE -U_FORTIFY_SOURCE)
endif()

# cdfs.c with DEBUG, as libjanus's default build compiles it (sdk/cmake/libjanus.cmake, LIBJANUS_DEBUG_RELEASE):
# the identifier's check is under #ifdef DEBUG.
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/measured/cdfs.c" PROPERTIES COMPILE_DEFINITIONS DEBUG)

enable_testing()
add_test(NAME cdfs_test COMMAND cdfs_test)
