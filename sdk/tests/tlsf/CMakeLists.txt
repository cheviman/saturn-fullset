# Name:         CMakeLists.txt
# Description:  tlsf_test: Janus's allocator (kernel/mm/tlsf.c, malloc's) built for the PC: the list each size goes in
#               against the reference's arithmetic, the addresses a long random sequence gets against the reference's
#               (#930), and nothing refused while a free block holds it (#1118).
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the Saturn build:
#   cmake -S sdk/tests/tlsf -B build/tlsf
#   cmake --build build/tlsf --config Release
#   ctest --test-dir build/tlsf -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(tlsf_test LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# A cache variable so a check can point the test at a copy of libjanus with a draft of tlsf.c, without touching the tree.
set(LIBJANUS "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/libjanus" CACHE PATH "libjanus folder the test builds")

# tlsf_test.c includes tlsf.c, for its static functions. sdk/tests/mm's host/ has the sys/cdefs.h that stands in for
# Janus's (it says why).
add_executable(tlsf_test tlsf_test.c)
target_include_directories(tlsf_test PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/../mm/host"
	"${LIBJANUS}/kernel/mm"
	"${LIBJANUS}/kernel")
if(MSVC)
	# C4146: a minus before an unsigned value, which is what gives ~0 << n and the lowest bit.
	target_compile_options(tlsf_test PRIVATE /W3 /WX /wd4146 /utf-8)
else()
	target_compile_options(tlsf_test PRIVATE -Wall -Wextra -Werror -U_FORTIFY_SOURCE)
endif()

enable_testing()
add_test(NAME tlsf_test COMMAND tlsf_test)
# The controls: a list and an address off by one must fail it.
add_test(NAME tlsf_test_control_list COMMAND tlsf_test --control list)
add_test(NAME tlsf_test_control_address COMMAND tlsf_test --control address)
set_tests_properties(tlsf_test_control_list tlsf_test_control_address PROPERTIES WILL_FAIL TRUE)
