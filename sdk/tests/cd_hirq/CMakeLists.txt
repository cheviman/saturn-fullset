# Name:         CMakeLists.txt
# Description:  The disc of the HIRQ flags' test (#956). sdk/tests/cd_hirq.py configures it, runs it with --sci-out
#               and checks what it prints.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
cmake_minimum_required(VERSION 3.21)
project(cd_hirq LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cd_hirq
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CD HIRQ"
)
target_compile_options(cd_hirq PRIVATE -Werror)
