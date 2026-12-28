# Name:         CMakeLists.txt
# Description:  satmodel, the model editor (#1049): its core, a library with no window and no display, and the window over it.
#               tools/CMakeLists.txt comes here only with SATURN_MODEL_EDITOR, since SDL takes longer to build than every
#               other tool together and needs, on Linux, the headers of a desktop.
# Version:      0.1.2
# Created:      26-12-2026
# Modified:     28-12-2026 (0.1.2: the emulator's host_text.cpp, which its png.cpp takes since a9ed3799)
#               28-12-2026 (0.1.1: the manifest is tools/utf8.manifest, which the other tools use too, #1094)
# Author:       Sebastian Toyos

# Every read and write of the editor's memory checked while it runs, for its tests: the window's state has to follow the
# model through each edit and each file (satmodel_test.py's "outlived").
option(SATURN_MODEL_EDITOR_ASAN "Build satmodel with the compiler's address sanitizer" OFF)
if(SATURN_MODEL_EDITOR_ASAN)
	if(MSVC)
		add_compile_options(/fsanitize=address /Zi)
		add_link_options(/INCREMENTAL:NO)
	else()
		add_compile_options(-fsanitize=address -g)
		add_link_options(-fsanitize=address)
	endif()
endif()

# chevoz's core is C++17, and so is the editor. The conversion is satasset's own C.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(EMU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../emu")
if(NOT EXISTS "${EMU_DIR}/third_party/SDL/CMakeLists.txt" OR NOT EXISTS "${EMU_DIR}/third_party/imgui/imgui.cpp")
	message(FATAL_ERROR "SATURN_MODEL_EDITOR takes the emulator, SDL and Dear ImGui from the emu submodule: git submodule update --init emu, and then git -C emu submodule update --init third_party/SDL third_party/imgui")
endif()

# The VDP1 that draws the converted model is the emulator's (draw.h). Only its core is built: no program, no test.
set(CHEVOZ_PROGRAMS OFF CACHE BOOL "" FORCE)
add_subdirectory("${EMU_DIR}" emu EXCLUDE_FROM_ALL)

add_library(satmodel_core STATIC
	view.cpp sine.c draw.cpp document.cpp edit.cpp capture.cpp commands.cpp
	"${EMU_DIR}/src/machine/png.cpp" "${EMU_DIR}/src/machine/host_text.cpp"
	${SATASSET_MODEL_SOURCES}
	$<TARGET_OBJECTS:stb_image> $<TARGET_OBJECTS:cjson>)
target_include_directories(satmodel_core
	PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/.."
	PRIVATE ../third_party/stb ../third_party/cjson "${EMU_DIR}/src"
		"${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/janus/libjanus/gamemath/fix16")
target_link_libraries(satmodel_core PUBLIC chevoz_core)
if(MSVC)
	# gamemath's table has the negative sines as unsigned words.
	set_source_files_properties(sine.c PROPERTIES COMPILE_OPTIONS "/wd4245;/wd4309;/wd4838")
endif()
if(NOT WIN32)
	target_link_libraries(satmodel_core PUBLIC m)
endif()

# SDL and Dear ImGui are the ones chevoz pins and builds (emu/CMakeLists.txt), without its patches: those are to SDL_GPU,
# and the editor draws with SDL's renderer, which also draws to memory with no display (--shot).
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
# What a window with pictures doesn't use, and takes most of SDL's build.
foreach(_part IN ITEMS AUDIO GPU CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR)
	set(SDL_${_part} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory("${EMU_DIR}/third_party/SDL" SDL EXCLUDE_FROM_ALL)

set(IMGUI_DIR "${EMU_DIR}/third_party/imgui")
add_library(satmodel_imgui STATIC
	"${IMGUI_DIR}/imgui.cpp" "${IMGUI_DIR}/imgui_draw.cpp" "${IMGUI_DIR}/imgui_tables.cpp" "${IMGUI_DIR}/imgui_widgets.cpp"
	"${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp" "${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp")
target_include_directories(satmodel_imgui PUBLIC "${IMGUI_DIR}" "${IMGUI_DIR}/backends")
target_link_libraries(satmodel_imgui PUBLIC SDL3::SDL3-static)
if(MSVC)
	target_compile_options(satmodel_imgui PRIVATE /W3)
endif()

# The interface looks as chevoz's: its theme as it is, with the fonts it takes, inside the program (OFL).
set(FONT_DIR "${EMU_DIR}/third_party/fonts")
set(FONT_NAMES "font_inter_regular;font_inter_semibold;font_mono_regular;font_fa_solid")
set(FONT_FILES "${FONT_DIR}/inter/Inter-Regular.ttf" "${FONT_DIR}/inter/Inter-SemiBold.ttf"
	"${FONT_DIR}/jetbrains-mono/JetBrainsMono-Regular.ttf" "${FONT_DIR}/fontawesome/fa-solid-900.otf")
set(FONTS_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp")
add_custom_command(OUTPUT "${FONTS_CPP}"
	COMMAND "${CMAKE_COMMAND}" "-DOUT=${FONTS_CPP}" "-DNAMES=${FONT_NAMES}" "-DFILES=${FONT_FILES}"
		-P "${EMU_DIR}/cmake/embed.cmake"
	DEPENDS ${FONT_FILES} "${EMU_DIR}/cmake/embed.cmake"
	COMMENT "Embedding satmodel's fonts"
	VERBATIM)

add_executable(satmodel main.cpp window.cpp "${EMU_DIR}/src/app/ui_theme.cpp" "${FONTS_CPP}")
if(MSVC)
	target_sources(satmodel PRIVATE ../utf8.manifest)
endif()
target_link_libraries(satmodel PRIVATE satmodel_core satmodel_imgui)
target_include_directories(satmodel PRIVATE "${EMU_DIR}/src")
