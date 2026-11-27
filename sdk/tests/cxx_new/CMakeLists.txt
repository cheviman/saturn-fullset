# Name:         CMakeLists.txt
# Description:  The C++ runtime without exceptions' project (#193): new.cxx, new and delete in every form
#               cxx_runtime checks, a class with a pure virtual function and a plain new that fails; own.cxx,
#               a program's own operator new and delete; each built with its control, and new.cxx once more
#               with the exception runtime forced in, the control of the map check. sdk/tests/cxx_new.py
#               configures it, runs the discs with --sci-out and checks what the master wrote and the maps.
# Version:      0.1.0
# Created:      27-11-2026
# Modified:     27-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cxx_new -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF

cmake_minimum_required(VERSION 3.21)
project(cxx_new LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cxx_new
	SOURCES new.cxx
	IP_TITLE "SATURN-FULLSET C++ NEW"
)

# The control: the last new asks for a size that fits, returns, and the check of the failing new must fail.
saturn_add_disc(cxx_new_control
	SOURCES new.cxx
	IP_TITLE "SATURN-FULLSET C++ NEW CONTROL"
)
target_compile_definitions(cxx_new_control PRIVATE CXX_NEW_CONTROL)

saturn_add_disc(cxx_new_own
	SOURCES own.cxx
	IP_TITLE "SATURN-FULLSET C++ OWN NEW"
)

# The control: no operator new or delete of its own, so Janus's are linked and the counts must be 0.
saturn_add_disc(cxx_new_own_control
	SOURCES own.cxx
	IP_TITLE "SATURN-FULLSET C++ OWN CONTROL"
)
target_compile_definitions(cxx_new_own_control PRIVATE CXX_NEW_OWN_CONTROL)

# The map check's control: new.cxx with __cxa_throw asked for, which takes libsupc++'s eh_throw.o and, through
# it, the unwinder; cxx_new.py's check of the map must find them there. Its disc isn't run.
saturn_add_disc(cxx_new_eh
	SOURCES new.cxx
	IP_TITLE "SATURN-FULLSET C++ NEW EH"
)
target_link_options(cxx_new_eh PRIVATE "LINKER:-u,___cxa_throw")
