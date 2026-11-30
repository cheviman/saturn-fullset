# Name:         CMakeLists.txt
# Description:  The C++ runtime without exceptions' project (#193): new.cxx, new and delete in every form
#               cxx_runtime checks, a class with a pure virtual function and a plain new that fails; own.cxx,
#               a program's own operator new and delete; each built with its control, and new.cxx once more
#               with the exception runtime forced in, the control of the map check; throw.cxx, built with
#               -fexceptions, a throw caught, with its control; string.cxx, std::string and std::wstring with
#               no exception runtime (#240), with its control linked against libstdc++'s members.
#               sdk/tests/cxx_new.py configures it, runs the discs with --sci-out and checks what the master
#               wrote and the maps.
# Version:      0.3.1
# Created:      27-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cxx_new -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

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

# A program built with -fexceptions (#193): nothing of Janus's throws any more, so this is what checks that the
# unwinder still finds a program's frames (janus-eh.x's tables, crtbegin's frame_dummy). After the call, so it
# comes after saturn_add_disc's -fno-exceptions, and the last one wins.
saturn_add_disc(cxx_new_throw
	SOURCES throw.cxx
	IP_TITLE "SATURN-FULLSET C++ THROW"
)
target_compile_options(cxx_new_throw PRIVATE -fexceptions)

# The control: the same throw with no handler, which must end in std::terminate's handler ([except.handle]).
saturn_add_disc(cxx_new_throw_control
	SOURCES throw.cxx
	IP_TITLE "SATURN-FULLSET C++ THROW CONTROL"
)
target_compile_options(cxx_new_throw_control PRIVATE -fexceptions)
target_compile_definitions(cxx_new_throw_control PRIVATE CXX_NEW_THROW_CONTROL)

# std::string and std::wstring (#240): their members come from libjanus's c++-string.cxx, built without
# exceptions, and cxx_new.py's check of its map must find none of the exception runtime.
saturn_add_disc(cxx_new_string
	SOURCES string.cxx
	IP_TITLE "SATURN-FULLSET C++ STRING"
)

# Its control: the same program with -lstdc++ on the link line before janus-main-c++.specs' group, so ld reads
# libstdc++ while the members are still undefined and takes them from its string-inst.o and wstring-inst.o, built
# with exceptions, as every program did before #240. Read before libjanus, libstdc++ also gives what c++-runtime.cxx
# stands for (new_op.o, pure.o, eh_terminate.o, functexcept.o): its map must show the exception runtime, and it
# must write what cxx_new_string writes.
saturn_add_disc(cxx_new_string_libstdcxx
	SOURCES string.cxx
	IP_TITLE "SATURN-FULLSET C++ STRING LIBSTDCXX"
)
target_link_libraries(cxx_new_string_libstdcxx PRIVATE stdc++)
