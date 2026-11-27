# Name:         CMakeLists.txt
# Description:  gamemath_test: Janus's gamemath/defs.h abs macro (the !__cplusplus branch) built for the PC, to
#               check that abs returns the magnitude of its argument, not 0 for non-negative values (#187).
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/gamemath -B build/gamemath
#   cmake --build build/gamemath --config Release
#   ctest --test-dir build/gamemath -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(gamemath_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")

add_executable(gamemath_test gamemath_test.c)
# ../mm/host gives the sys/cdefs.h Janus's headers include; ${LIBJANUS}/gamemath gives gamemath/defs.h.
# Janus's libc folder is never on the path, so stdlib.h is the host's, which declares abs as a function
# and leaves defs.h's #ifndef abs to define the macro, as picolibc's does on the Saturn.
target_include_directories(gamemath_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${LIBJANUS}/gamemath")
if(MSVC)
	target_compile_definitions(gamemath_test PRIVATE _CRT_SECURE_NO_WARNINGS)
	set_source_files_properties(gamemath_test.c PROPERTIES COMPILE_OPTIONS "/W4;/WX;/utf-8")
else()
	set_source_files_properties(gamemath_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-pedantic;-Werror")
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(gamemath_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME gamemath_test COMMAND gamemath_test)
