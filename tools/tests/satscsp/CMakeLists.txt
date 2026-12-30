# Name:         CMakeLists.txt
# Description:  satscsp's test (#1240): builds the assembler, assembles the echo, compiles it beside echo.h and
#               scsp_cd_level.c as they are (reference.c), and runs satscsp_test.py on both.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(satscsp_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

include(CTest)
include(CheckCSourceCompiles)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
set(SCSP_ASM "${ROOT}/tools/scsp_dsp")
set(SCSP_JANUS "${ROOT}/sdk/janus/libjanus/scu/bus/b/scsp")

if(MSVC)
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
	set(_warnings /W4 /utf-8 /WX)
else()
	set(_warnings -Wall -Wextra -pedantic -Werror)
endif()

add_executable(satscsp "${SCSP_ASM}/satscsp.c" "${SCSP_ASM}/scsp_dsp_asm.c")
target_compile_options(satscsp PRIVATE ${_warnings})
if(NOT WIN32)
	target_link_libraries(satscsp PRIVATE m)
endif()

set(_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(OUTPUT "${_generated}/echo_dsp.c" "${_generated}/echo_dsp.h"
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${_generated}"
	COMMAND satscsp asm "${SCSP_ASM}/examples/echo.scsp" "${_generated}/echo_dsp.c" "${_generated}/echo_dsp.h" echo_dsp
	DEPENDS satscsp "${SCSP_ASM}/examples/echo.scsp"
	VERBATIM)

# The quoted includes of a source are looked for beside it first: a copy of scsp_cd_level.c, away from the console's
# headers, so that reference.c's stubs are what it finds.
configure_file("${SCSP_JANUS}/scsp_cd_level.c" "${CMAKE_CURRENT_BINARY_DIR}/scsp_cd_level.c" COPYONLY)
add_executable(satscsp_reference reference.c "${CMAKE_CURRENT_BINARY_DIR}/scsp_cd_level.c" "${_generated}/echo_dsp.c")
target_include_directories(satscsp_reference PRIVATE stubs "${_generated}" "${ROOT}/sdk/tests/dsp_effect" "${SCSP_JANUS}")
check_c_source_compiles("#include <sys/cdefs.h>
__BEGIN_DECLS
__END_DECLS
int main(void) { return 0; }" SATSCSP_HAS_CDEFS)
if(NOT SATSCSP_HAS_CDEFS)
	target_include_directories(satscsp_reference PRIVATE stubs_cdefs)
endif()

add_test(NAME satscsp COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../satscsp_test.py"
	"$<TARGET_FILE:satscsp>" "$<TARGET_FILE:satscsp_reference>")
