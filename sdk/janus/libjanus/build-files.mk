# -*- mode: makefile -*-

IP_FILES:= \
	ip/ip.sx \
	ip/blobs/sys_aree.bin \
	ip/blobs/sys_arej.bin \
	ip/blobs/sys_aret.bin \
	ip/blobs/sys_areu.bin \
	ip/blobs/sys_init.bin \
	ip/blobs/sys_sec.bin

USER_FILES:= \
	build/build.post.bin.mk \
	build/build.post.iso-cue.mk \
	build/build.post.ss.mk \
	build/build.pre.mk \
	build/ip.bin.mk \
	build/build.janus.mk

HELPER_FILES:= \
	common/wrap-error

LDSCRIPTS:= \
	common/ldscripts/janus.x \
	common/ldscripts/janus-c++.x \
	common/ldscripts/janus-tls.x \
	common/ldscripts/janus-tls-blocks.x \
	common/ldscripts/janus-exit.x \
	common/ldscripts/janus-eh.x \
	common/ldscripts/janus-got.x \
	common/ldscripts/ip.x

SPECS:= \
	common/specs/janus.specs \
	common/specs/janus-main.specs \
	common/specs/janus-main-c++.specs \
	common/specs/ip.specs

# janus-crt0, not crt0 (#191): the toolchain's picolibc installs its own crt0.o in sh2eb-elf/lib, where Janus
# installs its start files, and an install into the toolchain's own folder overwrote it.
SUPPORT_SRCS:= \
	common/janus-crt0.sx \

# Keep this in SUPPORT_SRCS as the object file is copied to the tool-chain
SUPPORT_SRCS+= \
	kernel/sys/init.c

LIB_SRCS:= \
	kernel/reset-internal.c \
	kernel/internal.c \
	kernel/mm/internal.c

LIB_SRCS+= \
	bup/bup.c \
	bup/save.c \
	bup/save_pack.c

LIB_SRCS+= \
	kernel/dbgio/dbgio.c \
	kernel/dbgio/devices/cons/cons.c \
	kernel/dbgio/devices/mednafen-debug.c \
	kernel/dbgio/devices/null.c \
	kernel/dbgio/devices/sci.c \
	kernel/dbgio/devices/usb-cart.c \
	kernel/dbgio/devices/vdp1.c \
	kernel/dbgio/devices/vdp2.c \
	kernel/dbgio/font/default_font.c \
	kernel/dbgio/font/font.c

LIB_SRCS+= \
	kernel/crash/crash.c \
	kernel/crash/crash_screen.c \
	kernel/crash/crash_trace.c \
	kernel/crash/jsym.c

# watch_hooks.c first: the linker takes the first member of the archive that defines a name, and watch.c's are for a
# program that asks for watch_start() alone (#1203)
LIB_SRCS+= \
	kernel/watch/watch_hooks.c \
	kernel/watch/watch.c

LIB_SRCS+= \
	kernel/input/input.c \
	kernel/input/input_text.c

LIB_SRCS+= \
	kernel/link/pc_link.c \
	kernel/link/pc_link_core.c \
	kernel/link/pc_link_gdb.c \
	kernel/link/pc_link_gdb_entry.sx

# start.c: the description of Janus's own start, a member of its own so that a program's or libsgl's description
# takes its place (#583)
LIB_SRCS+= \
	kernel/sys/init-kept.c \
	kernel/sys/program.c \
	kernel/sys/program_jump.sx \
	kernel/sys/program_run.c \
	kernel/sys/start.c \
	kernel/sys/dma-queue.c \
	kernel/sys/dma-queue-internal.c \
	kernel/sys/log.c \
	kernel/sys/callback-list.c \
	kernel/sys/callback-list-internal.c \
	kernel/sys/first-state.c \
	kernel/sys/first-state-base.c \
	kernel/sys/first-state-cells.c \
	\
	kernel/mm/arena.c \
	kernel/mm/memb.c \
	kernel/mm/memb-internal.c \
	kernel/mm/mm_stats.c

# TLSF is required
LIB_SRCS+= \
	kernel/mm/tlsf.c \
	kernel/mm/lwram.c \
	kernel/mm/lwram_image.c \
	kernel/mm/overlay.c \
	kernel/mm/dram_cart_heap.c \
	kernel/mm/dram_cart_heap_saroo.c

LIB_SRCS+= \
	libc/prng/prng_xorshift32.c \
	libc/prng/prng_xorwow.c

LIB_SRCS+= \
	libc/atomic/atomic.c

LIB_SRCS+= \
	libc/stdio/stdio.c

LIB_SRCS+= \
	libc/sys/file.c \
	libc/sys/time.c

LIB_SRCS+= \
	libc/exit/abort.c \
	libc/exit/abort_entry.sx \
	libc/exit/assert.c \
	libc/exit/assert_entry.sx \
	libc/exit/assert_quiet.sx \
	libc/exit/_exit.c

LIB_SRCS+= \
	libc/stdlib/aligned_alloc.c \
	libc/stdlib/calloc.c \
	libc/stdlib/free.c \
	libc/stdlib/malloc.c \
	libc/stdlib/memalign.c \
	libc/stdlib/posix_memalign.c \
	libc/stdlib/realloc.c \
	libc/stdlib/malloc_rule.c

# The C++ runtime that doesn't throw (#193): taken by janus-main-c++.specs' -u ___cxa_pure_virtual
LIB_SRCS+= \
	common/c++-runtime.cxx

# std::string's and std::wstring's members without exceptions (#240): ld takes it for the first one a program
# calls, before libstdc++'s string-inst.o and wstring-inst.o
LIB_SRCS+= \
	common/c++-string.cxx

# In place of picolibc's (#926): common/janus-crt0.sx asks for them, so that ld takes these
LIB_SRCS+= \
	libc/string/memchr.sx \
	libc/string/memcmp.sx \
	libc/string/memcpy.sx \
	libc/string/memmove.sx

LIB_SRCS+= \
	libc/crc/crc.c

LIB_SRCS+= \
	kernel/fs/cd/cdfs.c \
	kernel/fs/cd/cdfs_path.c \
	kernel/fs/cd/cdfs_sector_read.c

LIB_SRCS+= \
	scu/bus/a/cs0/arp/arp.c

LIB_SRCS+= \
	scu/bus/a/cs0/dram-cart/dram-cart.c

LIB_SRCS+= \
	scu/bus/a/cs0/usb-cart/usb-cart.c

LIB_SRCS+= \
	gamemath/color/color.c \
\
	gamemath/fix16/fix16.c \
	gamemath/fix16/fix16_mat33.c \
	gamemath/fix16/fix16_mat43.c \
	gamemath/fix16/fix16_mat43_affine.c \
	gamemath/fix16/fix16_mat43_stack.c \
	gamemath/fix16/fix16_mat44.c \
	gamemath/fix16/fix16_plane.c \
	gamemath/fix16/fix16_sqrt.c \
	gamemath/fix16/fix16_str.c \
	gamemath/fix16/fix16_tan_trunc.c \
	gamemath/fix16/fix16_tan_trunc_step4.c \
	gamemath/fix16/fix16_trig.c \
	gamemath/fix16/fix16_trig_trunc.c \
	gamemath/fix16/fix16_quat.c \
	gamemath/fix16/fix16_vec2.c \
	gamemath/fix16/fix16_vec3.c \
	gamemath/fix16/fix16_vec4.c \
	gamemath/fix16/fix16_vec_newton.c \
\
	gamemath/fix16/c++/fix16_vec3.cxx \
\
	gamemath/int16.c \
	gamemath/int32.c \
	gamemath/uint16.c \
	gamemath/uint32.c \
	gamemath/uint64.c \
	gamemath/math3d.c \
	gamemath/math3d_view.c \
\
	scu/bus/a/cs2/cd-block/cd-block_ahead.c \
	scu/bus/a/cs2/cd-block/cd-block_cdda.c \
	scu/bus/a/cs2/cd-block/cd-block_cmds.c \
	scu/bus/a/cs2/cd-block/cd-block_execute.c \
	scu/bus/a/cs2/cd-block/cd-block_init.c \
	scu/bus/a/cs2/cd-block/cd-block_power.c \
	scu/bus/a/cs2/cd-block/cd-block_read.c \
	scu/bus/a/cs2/cd-block/cd-block/store.c \
	scu/bus/a/cs2/saroo/saroo.c \
	scu/bus/a/cs2/saroo/saroo_ram.c \
	\
	scu/bus/b/scsp/scsp_cd_level.c \
	scu/bus/b/scsp/scsp_dsp.c \
	scu/bus/b/scsp/scsp_dsp_program.c \
	scu/bus/b/scsp/scsp_feed.c \
	scu/bus/b/scsp/scsp_pcm.c \
	scu/bus/b/scsp/scsp_place.c \
	scu/bus/b/scsp/scsp_init.c \
	scu/bus/b/scsp/scsp_sound.c \
	scu/bus/b/scsp/scsp_sound_dsp.c \
	\
	scu/bus/b/vdp/vdp-internal.c \
	scu/bus/b/vdp/vdp1_cmdt.c \
	scu/bus/b/vdp/vdp1_env.c \
	scu/bus/b/vdp/vdp1_erase.c \
	scu/bus/b/vdp/vdp1_time.c \
	scu/bus/b/vdp/vdp1_vram.c \
	scu/bus/b/vdp/vdp2_cram.c \
	scu/bus/b/vdp/vdp2_regs.c \
	scu/bus/b/vdp/vdp2_scrn_back.c \
	scu/bus/b/vdp/vdp2_scrn_bitmap.c \
	scu/bus/b/vdp/vdp2_scrn_cc.c \
	scu/bus/b/vdp/vdp2_scrn_cell.c \
	scu/bus/b/vdp/vdp2_scrn_color_offset.c \
	scu/bus/b/vdp/vdp2_scrn_display.c \
	scu/bus/b/vdp/vdp2_scrn_external.c \
	scu/bus/b/vdp/vdp2_scrn_fields.c \
	scu/bus/b/vdp/vdp2_access.c \
	scu/bus/b/vdp/vdp2_scrn_lncl.c \
	scu/bus/b/vdp/vdp2_scrn_ls.c \
	scu/bus/b/vdp/vdp2_scrn_mosaic.c \
	scu/bus/b/vdp/vdp2_scrn_priority.c \
	scu/bus/b/vdp/vdp2_scrn_reduction.c \
	scu/bus/b/vdp/vdp2_scrn_rotation.c \
	scu/bus/b/vdp/vdp2_scrn_scroll.c \
	scu/bus/b/vdp/vdp2_scrn_sf.c \
	scu/bus/b/vdp/vdp2_scrn_vcs.c \
	scu/bus/b/vdp/vdp2_sprite.c \
	scu/bus/b/vdp/vdp2_split.c \
	scu/bus/b/vdp/vdp2_tvmd.c \
	scu/bus/b/vdp/vdp2_usage.c \
	scu/bus/b/vdp/vdp2_vram.c \
	scu/bus/b/vdp/vdp2_vram_tables.c \
	scu/bus/b/vdp/vdp_frame.c \
	scu/bus/b/vdp/vdp_init.c \
	kernel/sys/program_message.c \
	scu/bus/b/vdp/vdp_sync.c \
	\
	scu/bus/cpu/cpu_cache.c \
	scu/bus/cpu/cpu_divu.c \
	scu/bus/cpu/cpu_dmac.c \
	scu/bus/cpu/cpu_dual.c \
	scu/bus/cpu/cpu_dual_entries.sx \
	scu/bus/cpu/cpu_exceptions.sx \
	scu/bus/cpu/cpu_frt.c \
	scu/bus/cpu/cpu_init.c \
	scu/bus/cpu/cpu_job.c \
	scu/bus/cpu/cpu_perf.c \
	scu/bus/cpu/cpu_sci.c \
	scu/bus/cpu/cpu_sci_tx.c \
	scu/bus/cpu/cpu_ubc.c \
	scu/bus/cpu/cpu_wdt.c \
	\
	scu/bus/cpu/smpc/smpc_init.c \
	scu/bus/cpu/smpc/smpc_peripheral.c \
	scu/bus/cpu/smpc/smpc_peripherals.c \
	scu/bus/cpu/smpc/smpc_port.c \
	scu/bus/cpu/smpc/smpc_rtc.c \
	scu/bus/cpu/smpc/smpc_smc.c \
	scu/bus/cpu/smpc/smpc_smem.c \
	scu/bus/cpu/smpc/smpc_wheel_force.c \
	\
	scu/scu-internal.c \
	scu/scu_init.c \
	scu/scu_dma.c \
	scu/scu_dsp.c \
	scu/scu_ic.c \
	scu/scu_ic_entries.sx \
	scu/scu_ic_refuse.sx \
	scu/scu_timer.c

HEADER_FILES:= \
	./janus.h \
	./intellisense.h \
	./ip/ip.h

INSTALL_HEADER_FILES:= \
	./:janus.h:./

INSTALL_HEADER_FILES+= \
	./:intellisense.h:./

INSTALL_HEADER_FILES+= \
	./:bios.h:./janus/

INSTALL_HEADER_FILES+= \
	./bup/:bup.h:./janus/

INSTALL_HEADER_FILES+= \
	./bup/:save.h:./janus/

INSTALL_HEADER_FILES+= \
	./bup/:save_pack.h:./janus/

# cdefs.h in include/janus/sys, not include/sys (#48): a program finds it first there (-I include/janus), and
# its #include_next goes on to picolibc's, which an install into the toolchain's own folder would overwrite in
# include/sys.
INSTALL_HEADER_FILES+= \
	./libc/libc/sys/:cdefs.h:./janus/sys/

# malloc.h in include/janus, as cdefs.h (#334): a program finds it before picolibc's <malloc.h>, which declares
# functions no Janus link defines, and an install into the toolchain's own folder leaves picolibc's as it is.
INSTALL_HEADER_FILES+= \
	./libc/libc/:malloc.h:./janus/

INSTALL_HEADER_FILES+= \
	./kernel/sys/:init.h:./sys/

INSTALL_HEADER_FILES+= \
	./libc/libc/:crc.h:./

INSTALL_HEADER_FILES+= \
	./libc/libc/:prng.h:./

INSTALL_HEADER_FILES+= \
	./gamemath/:gamemath.h:janus/ \
\
	./gamemath/gamemath/:angle.h:janus/gamemath/ \
	./gamemath/gamemath/:color.h:janus/gamemath/ \
	./gamemath/gamemath/color/:hsv.h:janus/gamemath/color/ \
	./gamemath/gamemath/color/:rgb1555.h:janus/gamemath/color/ \
	./gamemath/gamemath/color/:rgb888.h:janus/gamemath/color/ \
\
	./gamemath/gamemath/:fix16.h:janus/gamemath/ \
	./gamemath/gamemath/fix16/:fix16_mat33.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_mat43.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_mat43_affine.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_mat43_stack.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_mat44.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_plane.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_quat.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_screen_plane.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_trig.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_trig_trunc.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_vec2.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_vec3.h:janus/gamemath/fix16/ \
	./gamemath/gamemath/fix16/:fix16_vec4.h:janus/gamemath/fix16/ \
\
	./gamemath/gamemath/:defs.h:janus/gamemath/ \
	./gamemath/gamemath/:float.h:janus/gamemath/ \
	./gamemath/gamemath/:int8.h:janus/gamemath/ \
	./gamemath/gamemath/:int16.h:janus/gamemath/ \
	./gamemath/gamemath/:int32.h:janus/gamemath/ \
	./gamemath/gamemath/:lcg.h:janus/gamemath/ \
	./gamemath/gamemath/:math3d.h:janus/gamemath/ \
	./gamemath/gamemath/:uint8.h:janus/gamemath/ \
	./gamemath/gamemath/:uint16.h:janus/gamemath/ \
	./gamemath/gamemath/:uint32.h:janus/gamemath/ \
	./gamemath/gamemath/:uint64.h:janus/gamemath/

INSTALL_HEADER_FILES+= \
	./ip/:ip.h:janus/

INSTALL_HEADER_FILES+= \
	./kernel/dbgio/:dbgio.h:janus/

INSTALL_HEADER_FILES+= \
	./kernel/input/:input.h:janus/

INSTALL_HEADER_FILES+= \
	./kernel/watch/:watch.h:janus/

INSTALL_HEADER_FILES+= \
	./kernel/link/:pc_link.h:janus/

INSTALL_HEADER_FILES+= \
	./kernel/mm/:arena.h:janus/mm/ \
	./kernel/mm/:memb.h:janus/mm/ \
	./kernel/mm/:mm_stats.h:janus/mm/ \
	./kernel/mm/:mm_layout.h:janus/mm/ \
	./kernel/mm/:lwram.h:janus/mm/ \
	./kernel/mm/:malloc_rule.h:janus/mm/ \
	./kernel/mm/:overlay.h:janus/mm/ \
	./kernel/mm/:overlay_file.h:janus/mm/ \
	./kernel/mm/:dram_cart_heap.h:janus/mm/

ifeq ($(strip $(JANUS_OPTION_MALLOC_IMPL)),tlsf)
INSTALL_HEADER_FILES+= \
	./kernel/mm/:tlsf.h:janus/mm/
endif

INSTALL_HEADER_FILES+= \
	./kernel/sys/:dma-queue.h:janus/sys/

INSTALL_HEADER_FILES+= 	./kernel/sys/:log.h:janus/sys/

INSTALL_HEADER_FILES+= 	./kernel/sys/:profile.h:janus/sys/

INSTALL_HEADER_FILES+= \
	./kernel/sys/:program.h:janus/sys/ \
	./kernel/sys/program/:program_file.h:janus/sys/

INSTALL_HEADER_FILES+= \
	./kernel/sys/:callback-list.h:janus/sys/

# A system's first state as the program describes it, Janus's base state and its cell set (#584)
INSTALL_HEADER_FILES+= \
	./kernel/sys/:first-state.h:janus/sys/

INSTALL_HEADER_FILES+= \
	./kernel/fs/cd/:cdfs.h:janus/fs/cd/

INSTALL_HEADER_FILES+= \
	./scu/:scu.h:janus/ \
	./scu/scu/:dma.h:janus/scu/ \
	./scu/scu/:dma_rules.h:janus/scu/ \
	./scu/scu/:dsp.h:janus/scu/ \
	./scu/scu/:ic.h:janus/scu/ \
	./scu/scu/:map.h:janus/scu/ \
	./scu/scu/:timer.h:janus/scu/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs2/cd-block/:cd-block.h:janus/ \
	./scu/bus/a/cs2/cd-block/cd-block/:cmd.h:janus/cd-block/ \
	./scu/bus/a/cs2/cd-block/cd-block/:read.h:janus/cd-block/ \
	./scu/bus/a/cs2/cd-block/cd-block/:store.h:janus/cd-block/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs2/saroo/:saroo.h:janus/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs0/dram-cart/:dram-cart.h:janus/ \
	./scu/bus/a/cs0/dram-cart/:dram-cart/map.h:janus/dram-cart/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs0/flash/:flash.h:janus/ \
	./scu/bus/a/cs0/flash/flash/:map.h:janus/flash/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs0/arp/:arp.h:janus/ \
	./scu/bus/a/cs0/arp/arp/:map.h:janus/arp/

INSTALL_HEADER_FILES+= \
	./scu/bus/a/cs0/usb-cart/:usb-cart.h:janus/ \
	./scu/bus/a/cs0/usb-cart/usb-cart/:map.h:janus/usb-cart/

INSTALL_HEADER_FILES+= \
	./scu/bus/b/scsp/:scsp.h:janus/ \
	./scu/bus/b/scsp/scsp/:sound.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:song.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:map.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:slot.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:cd_level.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:control.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:dsp.h:janus/scsp/ \
	./scu/bus/b/scsp/scsp/:place.h:janus/scsp/

INSTALL_HEADER_FILES+= \
	./scu/bus/b/vdp/:vdp.h:janus/ \
	./scu/bus/b/vdp/:vdp_frame.h:janus/ \
	./scu/bus/b/vdp/:vdp1.h:janus/ \
	./scu/bus/b/vdp/vdp1/:cmdt.h:janus/vdp1/ \
	./scu/bus/b/vdp/vdp1/:corners.h:janus/vdp1/ \
	./scu/bus/b/vdp/vdp1/:env.h:janus/vdp1/ \
	./scu/bus/b/vdp/vdp1/:map.h:janus/vdp1/ \
	./scu/bus/b/vdp/vdp1/:vram.h:janus/vdp1/ \
	./scu/bus/b/vdp/:vdp2.h:janus/ \
	./scu/bus/b/vdp/vdp2/:access.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:cram.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:fields.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:map.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_bitmap.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_cell.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_fields.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_funcs.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_macros.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_rotation.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:scrn_shared.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:sprite.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:split.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:tvmd.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:usage.h:janus/vdp2/ \
	./scu/bus/b/vdp/vdp2/:vram.h:janus/vdp2/

INSTALL_HEADER_FILES+= \
	./scu/bus/cpu/:cpu.h:janus/ \
	./scu/bus/cpu/cpu/:cache.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:divu.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:dmac.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:dual.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:endian.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:frt.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:instructions.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:intc.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:job.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:map.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:perf.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:registers.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:sci.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:sync.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:ubc.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:wdt.h:janus/cpu/ \
	./scu/bus/cpu/cpu/:which.h:janus/cpu/

INSTALL_HEADER_FILES+= \
	./scu/bus/cpu/smpc/:smpc.h:janus/ \
	./scu/bus/cpu/smpc/smpc/:peripheral.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:map.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:port.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:rtc.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:smem.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:wheel_force.h:janus/smpc/ \
	./scu/bus/cpu/smpc/smpc/:smc.h:janus/smpc/
