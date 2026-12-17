# Name:         CMakeLists.txt
# Description:  mm_test: Janus's arena and memb allocators built for the PC and checked against their
#               contract (#75): every block inside its buffer, aligned, and never one over another.
# Version:      0.1.1
# Created:      19-11-2026
# Modified:     16-12-2026 (0.1.1: host/malloc.h, for macOS, #29)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/mm -B build/mm
#   cmake --build build/mm --config Release
#   ctest --test-dir build/mm -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(mm_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of libjanus that holds a draft of arena.c or
# memb.c, without touching the tree.
set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")

# Janus's sources as they are: only the test's own file gets our warnings, so a warning of theirs on a
# 64-bit host (arena.c rounds pointers in uint32_t) doesn't stop the test that measures them.
add_executable(mm_test
	mm_test.c
	"${LIBJANUS}/kernel/mm/arena.c"
	"${LIBJANUS}/kernel/mm/memb.c")
# host/ first: its sys/cdefs.h, internal.h and malloc.h stand in for Janus's and the host's (each says why). Janus's
# libc folder is never on the path, so assert.h, stdlib.h and string.h are the host's.
target_include_directories(mm_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${LIBJANUS}/gamemath"
	"${LIBJANUS}/kernel/mm")
if(MSVC)
	target_compile_definitions(mm_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(mm_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(mm_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# Ubuntu's gcc turns _FORTIFY_SOURCE on when it optimizes; its wrappers are glibc's only C use of
	# __always_inline, which host/sys/cdefs.h gives Janus's meaning (it says why).
	target_compile_options(mm_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME mm_test COMMAND mm_test)
