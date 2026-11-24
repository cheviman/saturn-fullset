# Name:         CMakeLists.txt
# Description:  The C++ runtime test's project (#48, step 4): a C++ program that checks static constructors and
#               their priorities, a function-local static, new and delete, <vector>, <string>, the destructors and
#               a pure virtual call, and writes the results through printf; built twice: as the SDK leaves it, and
#               the control, whose constructors of default priority don't run. sdk/tests/cxx_runtime.py configures
#               it, runs both discs with --sci-out and checks what each CPU wrote.
# Version:      0.1.0
# Created:      24-11-2026
# Modified:     24-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cxx_runtime -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF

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