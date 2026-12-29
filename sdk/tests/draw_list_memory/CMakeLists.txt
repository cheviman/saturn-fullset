# Name:         CMakeLists.txt
# Description:  The draw_list memory test (#1152): draw_list_memory_heap draws scene.h's frame through a list from the
#               heap (draw_list_init), draw_list_memory_own through one in an array of its own that holds it exactly
#               (draw_list_memory_init) and draw_list_memory_split with the sort's arrays in low work RAM
#               (draw_list_memory_split_init): draw_list_memory.py checks that the three leave the same VDP1 VRAM and
#               frame, and that the last two link no malloc(). draw_list_memory_noheap fills the heap before
#               draw_list_init; draw_list_memory_noheap_ndebug is that program over a draw_list.c without its asserts.
#               The control, draw_list_memory_short, gives one table fewer than the frame takes.
#               draw_list_memory_deinit gives the list back 512 times and draws with none (#1153), and
#               draw_list_memory_again takes it once more; their control, draw_list_memory_leak, keeps as much of the heap
#               each time.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.0: draw_list_deinit, #1153)
# Author:       Sebastian Toyos

# saturn_add_disc of main.c with the variant's definition.
function(draw_list_memory_disc name title definition)
	saturn_add_disc(${name}
		SOURCES main.c ${ARGN}
		LIBRARIES layer2d
		IP_TITLE "${title}"
	)
	if(NOT definition STREQUAL "")
		target_compile_definitions(${name} PRIVATE ${definition})
	endif()
endfunction()

draw_list_memory_disc(draw_list_memory_heap "SATURN-FULLSET DRAW LIST MEMORY HEAP" "")
draw_list_memory_disc(draw_list_memory_own "SATURN-FULLSET DRAW LIST MEMORY OWN" MEMORY_OWN=1)
draw_list_memory_disc(draw_list_memory_split "SATURN-FULLSET DRAW LIST MEMORY SPLIT" MEMORY_SPLIT=1)
draw_list_memory_disc(draw_list_memory_short "SATURN-FULLSET DRAW LIST MEMORY SHORT" MEMORY_SHORT=1)
draw_list_memory_disc(draw_list_memory_noheap "SATURN-FULLSET DRAW LIST MEMORY NOHEAP" MEMORY_NOHEAP=1)
draw_list_memory_disc(draw_list_memory_deinit "SATURN-FULLSET DRAW LIST MEMORY DEINIT" MEMORY_DEINIT=1)
draw_list_memory_disc(draw_list_memory_again "SATURN-FULLSET DRAW LIST MEMORY AGAIN" MEMORY_DEINIT=2)
draw_list_memory_disc(draw_list_memory_leak "SATURN-FULLSET DRAW LIST MEMORY LEAK" "MEMORY_DEINIT=1;MEMORY_LEAK=1")

# draw_list.c without its asserts, as LIBJANUS_DEBUG_RELEASE 0 builds it, made as draw_list_windows' copies are (its
# CMakeLists.txt says why each step). draw_list_alloc.c, which has no assert, is the library's.
get_filename_component(_draw_list "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d/draw_list.c" ABSOLUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_draw_list}")
file(READ "${_draw_list}" _source)
set(_copy "${CMAKE_CURRENT_BINARY_DIR}/draw_list_ndebug.c")
file(WRITE "${_copy}" "#undef NDEBUG\n#define NDEBUG\n${_source}")
set_source_files_properties("${_copy}" PROPERTIES
	COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_CURRENT_BINARY_DIR}/="
	INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../../janus/liblayer2d")
draw_list_memory_disc(draw_list_memory_noheap_ndebug "SATURN-FULLSET DRAW LIST MEMORY NOHEAP NDEBUG" MEMORY_NOHEAP=1
	"${_copy}")
