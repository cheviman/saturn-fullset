# Name:         CMakeLists.txt
# Description:  Janus's vdp_frame (#582): the disc main.c makes and its controls, each a copy of vdp_frame.c with one
#               option broken, linked in its place; sdk/tests/vdp_frame.py configures this project, builds the discs and
#               runs them.
# Version:      0.2.2
# Created:      09-12-2026
# Modified:     29-12-2026 (0.2.2: the texts of the controls interlaced, fbcr and list, #1206),
#               29-12-2026 (0.2.1: the control list's text, #550), 25-12-2026 (0.2.0: the control shown, #1041)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp_frame -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp_frame LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(vdp_frame
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP FRAME"
)

# The controls, each of which vdp_frame.py must fail: a copy of vdp_frame.c changed at configure time, linked before
# libjanus.a, so the archive's is never taken (a vdp_frame.c without the text stops the configure).
# - kept: the count goes below 0 where it stays at 0;
# - made_up: frames shorter than late_fields made up too;
# - reload: the count back to 0, not to reload;
# - interlaced: the rule outside interlace in double-density interlace too;
# - wait: a wait for count + 2 V-blank-ins;
# - blank: a wait called inside the V blank, the count at 0 where it stays, waits for a V-blank-in anyway;
# - regs: the registers at every V-blank-in, not once after each frame's end;
# - regs_cpu: the CPU's 144 writes from the last register to the first;
# - regs_wait: the DMA not waited for, with regs_wait;
# - regs_each: the registers after a frame's end only, with regs_each;
# - rotation: VDP_FRAME_ROTATION_WITH_REGS at every V-blank-in;
# - shown: VDP_FRAME_ROTATION_SHOWN whatever screens are on;
# - mask: the callback at the handler's mask, whatever after_mask says;
# - ist: no IST write after the callback;
# - fbcr: FBCR written after a loop longer than a line, past the first H-blank-in after the V-blank-out;
# - list: the list at every V-blank-out.
set(_frame_source "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp/vdp_frame.c")
set(_controls kept made_up reload interlaced wait blank regs regs_cpu regs_wait regs_each rotation shown mask ist fbcr list)
set(_kept_from "    case VDP_FRAME_LATE_KEPT:\n    default:\n        break;\n")
set(_kept_to "    case VDP_FRAME_LATE_KEPT:\n    default:\n        frame->count = (int8_t)(count - 1); /* kept */\n        break;\n")
set(_made_up_from "if ((frame->fields >= frame->late_fields) && (count > INT8_MIN)) {")
set(_made_up_to "if (count > INT8_MIN) { /* made_up */")
set(_reload_from "        frame->count = frame->reload;\n")
set(_reload_to "        frame->count = 0; /* reload */\n")
set(_interlaced_from "return (vdp_frame_late_t)(_frame_interlaced() ? frame->late_interlaced : frame->late);")
set(_interlaced_to "return (vdp_frame_late_t)(_frame_interlaced() ? frame->late : frame->late); /* interlaced */")
set(_wait_from "const uint32_t target = frame->vblank_ins + (uint32_t)count + 1;")
set(_wait_to "const uint32_t target = frame->vblank_ins + (uint32_t)count + 2; /* wait */")
set(_blank_from "if (!((count == 0) && _frame_count_stays(frame) && vdp2_tvmd_vblank_in())) {")
set(_blank_to "if (!((count == 0) && _frame_count_stays(frame) && false)) { /* blank */")
set(_regs_from "        frame->regs_due = false;\n")
set(_regs_to "        /* regs */\n")
set(_regs_cpu_from "        for (uint32_t k = 0; k < VDP_FRAME_REGS_WORDS; k++) {\n")
set(_regs_cpu_to "        for (uint32_t k = VDP_FRAME_REGS_WORDS; k-- > 0;) { /* regs_cpu */\n")
set(_regs_wait_from "        if (wait) {\n")
set(_regs_wait_to "        if (wait && false) { /* regs_wait */\n")
set(_regs_each_from "frame->regs_each ? (frame->count <= 0) : frame->regs_due;")
set(_regs_each_to "frame->regs_due; /* regs_each */")
set(_rotation_from "((frame->rotation == VDP_FRAME_ROTATION_WITH_REGS) && regs)")
set(_rotation_to "(frame->rotation == VDP_FRAME_ROTATION_WITH_REGS) /* rotation */")
set(_shown_from "((frame->rotation == VDP_FRAME_ROTATION_SHOWN) && _frame_rotation_shown())")
set(_shown_to "((frame->rotation == VDP_FRAME_ROTATION_SHOWN) && (_frame_rotation_shown() || true)) /* shown */")
set(_mask_from "(frame->after_mask != VDP_FRAME_MASK_KEEP) ? frame->after_mask : mask;")
set(_mask_to "(false && (frame->after_mask != VDP_FRAME_MASK_KEEP)) ? frame->after_mask : mask; /* mask */")
set(_ist_from "if (frame->after_ist_write) {")
set(_ist_to "if (false && frame->after_ist_write) { /* ist */")
set(_fbcr_from "        if (frame->fbcr_write) {\n")
set(_fbcr_to "        if (frame->fbcr_write) {\n            for (volatile uint32_t k = 0; k < 1000; k++) { } /* fbcr */\n")
set(_list_from "        if (send) {\n")
set(_list_to "        if (send || true) { /* list */\n")

file(READ "${_frame_source}" _frame)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_frame_source}")
foreach(_name IN LISTS _controls)
	string(FIND "${_frame}" "${_${_name}_from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "vdp_frame's control ${_name}: ${_frame_source} has no text to change")
	endif()
	string(REPLACE "${_${_name}_from}" "${_${_name}_to}" _changed "${_frame}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	set(_copy "${CMAKE_CURRENT_BINARY_DIR}/vdp_frame_${_name}.c")
	file(CONFIGURE OUTPUT "${_copy}" CONTENT "${_changed}" @ONLY NEWLINE_STYLE UNIX)
	saturn_add_disc(vdp_frame_${_name}
		SOURCES main.c "${_copy}"
		IP_TITLE "SATURN-FULLSET VDP FRAME"
	)
	# The copy's own includes: vdp-internal.h, beside vdp_frame.c, and the scu-internal.h it includes.
	target_include_directories(vdp_frame_${_name} PRIVATE "${SATURN_SDK}/janus/libjanus/scu/bus/b/vdp"
		"${SATURN_SDK}/janus/libjanus/scu")
endforeach()
