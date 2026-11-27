# Name:         CMakeLists.txt
# Description:  arp_test: Janus's ARP function callback setter (arp.c) built for the PC, to check that
#               arp_function_callback_set clears the whole arp_callback_t from its start (#187).
# Version:      0.1.0
# Created:      26-11-2026
# Modified:     26-11-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/arp -B build/arp
#   cmake --build build/arp --config Release
#   ctest --test-dir build/arp -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(arp_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")
# The folder that holds arp.c and the arp/ headers. A cache variable so the same test measures another
# copy of the setter (libyaul's) without touching the tree.
set(ARP_DIR "${LIBJANUS}/scu/bus/a/cs0/arp" CACHE PATH "folder with the arp.c the test builds")

# arp.c includes "arp-internal.h" in quotes, which the compiler looks for first beside the source file,
# where Janus's real one sits and brings in the SH-2's headers. From a byte-for-byte copy in the build
# folder it finds host/arp-internal.h instead. configure_file copies again whenever the source changes.
# The copy is not one of the executable's sources: arp_test.c includes it, so _callback and _handler,
# static in arp.c, are in the test's scope.
configure_file("${ARP_DIR}/arp.c" "${CMAKE_CURRENT_BINARY_DIR}/measured/arp.c" COPYONLY)

add_executable(arp_test arp_test.c)
# host/ first: its cpu/intc.h, cpu/instructions.h, flash.h and arp-internal.h stand in for the SH-2 ones.
# ../mm/host gives the sys/cdefs.h every Janus header needs. The measured/ folder is on the path so
# arp_test.c's #include "arp.c" finds the copy; ARP_DIR gives arp.h. Janus's libc folder is never on the
# path, so stdio.h, stdlib.h and string.h are the host's.
target_include_directories(arp_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/host"
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${CMAKE_CURRENT_BINARY_DIR}/measured"
	"${ARP_DIR}")
if(MSVC)
	target_compile_definitions(arp_test PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
	# As in mm_test: glibc's _FORTIFY_SOURCE wrappers are its only C use of __always_inline, which
	# ../mm/host/sys/cdefs.h gives Janus's meaning.
	target_compile_options(arp_test PRIVATE -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME arp_test COMMAND arp_test)
