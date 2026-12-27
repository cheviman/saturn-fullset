# Name:         CMakeLists.txt
# Description:  janus's tests on this computer: its updater (update_test.py, #43), its release's requirements
#               (release_test.py, #440) and its other commands (janus_test.py)
# Version:      0.2.0
# Created:      24-12-2026
# Modified:     26-12-2026 (0.2.0: release_test.py, #440)
# Author:       Sebastian Toyos

# With the PC's own compiler, apart from the tools' build; sdk/tests/ci_checks.py finds it:
#   cmake -S tools/tests/update -B build/update
#   cmake --build build/update --config Release
#   ctest --test-dir build/update -C Release --output-on-failure

cmake_minimum_required(VERSION 3.21)
project(janus_update_test LANGUAGES C CXX)

# The tools' own build, of which only janus and the launcher are made.
add_subdirectory(../.. tools EXCLUDE_FROM_ALL)
add_custom_target(janus_programs ALL DEPENDS janus janus_launcher)
# 3.10: update_test.py and update_check.py use what older ones lack, and macOS has a 3.9 of its own that CMake takes first
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

enable_testing()
add_test(NAME janus_update COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/update_test.py"
	"$<TARGET_FILE:janus>" "$<TARGET_FILE:janus_launcher>" --cmake "${CMAKE_COMMAND}")
add_test(NAME janus_commands COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../janus_test.py" "$<TARGET_FILE:janus>")
add_test(NAME janus_release COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../release_test.py" "$<TARGET_FILE:janus>")
# An update cut at each of its steps: about 50 of them, two updates and a rollback each.
set_tests_properties(janus_update PROPERTIES TIMEOUT 1200)
