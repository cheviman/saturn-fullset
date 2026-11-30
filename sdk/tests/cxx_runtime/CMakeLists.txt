# Name:         CMakeLists.txt
# Description:  The C++ runtime test's project (#48, step 4): a C++ program that checks static constructors and
#               their priorities, a function-local static, new and delete, <vector>, <string>, the destructors and
#               a pure virtual call, and writes the results through printf; built twice: as the SDK leaves it, and
#               the control, whose constructors of default priority don't run; and twice more with a linker script
#               of its own (#206), with Janus's fragments and without janus-exit.x. sdk/tests/cxx_runtime.py
#               configures it, runs the four discs with --sci-out and checks what each CPU wrote.
# Version:      0.2.1
# Created:      24-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cxx_runtime -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cxx_runtime LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cxx_runtime
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET C++"
)

# The control: a -1 in .ctors.00000 stops crtend's walk before the constructors of default priority (main.cxx),
# and cxx_runtime.py's checks of them must fail.
saturn_add_disc(cxx_runtime_control
	SOURCES main.cxx
	IP_TITLE "SATURN-FULLSET C++ CONTROL"
)
target_compile_definitions(cxx_runtime_control PRIVATE CXX_RUNTIME_CONTROL)

# #206: the same program linked with a script of its own, as a game's can be: janus.x's text, which takes what Janus
# places for picolibc and the C++ runtime from its fragments (janus-exit.x, janus-eh.x, janus-got.x, the
# thread-local ones). It must write what cxx_runtime writes: ~Global and the priority 101 destructor run from _fini,
# which __sys_init registers with atexit, and janus-eh.x places the unwinder's tables <string>'s members bring
# from libstdc++ (#193).
# Its control, cxx_runtime_noexit, is that script without janus-exit.x: exit runs no atexit function, _fini among
# them, and the master stops after "main returns".
set(_janus_x "${SATURN_SDK}/janus/libjanus/common/ldscripts/janus.x")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_janus_x}")
file(READ "${_janus_x}" _script)
set(_exit_include "INCLUDE ldscripts/janus-exit.x")
string(FIND "${_script}" "${_exit_include}" _first)
string(FIND "${_script}" "${_exit_include}" _last REVERSE)
if(_first EQUAL -1 OR NOT _first EQUAL _last)
	message(FATAL_ERROR "${_janus_x}: '${_exit_include}' must be there once")
endif()
string(REPLACE "${_exit_include}" "" _script_noexit "${_script}")
# Written only when they change, so the discs aren't linked again at every configure.
foreach(_pair IN ITEMS "own.x|_script" "noexit.x|_script_noexit")
	string(REPLACE "|" ";" _pair "${_pair}")
	list(GET _pair 0 _file)
	list(GET _pair 1 _var)
	file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${_file}.new" "${${_var}}")
	file(COPY_FILE "${CMAKE_CURRENT_BINARY_DIR}/${_file}.new" "${CMAKE_CURRENT_BINARY_DIR}/${_file}" ONLY_IF_DIFFERENT)
endforeach()

saturn_add_disc(cxx_runtime_own
	SOURCES main.cxx
	LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/own.x"
	IP_TITLE "SATURN-FULLSET C++ OWN"
)

saturn_add_disc(cxx_runtime_noexit
	SOURCES main.cxx
	LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/noexit.x"
	IP_TITLE "SATURN-FULLSET C++ NOEXIT"
)
