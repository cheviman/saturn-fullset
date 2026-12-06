# -*- mode: makefile -*-

LIB_SRCS:= \
	event.c \
	interface_check.c \
	list.c \
	math.c \
	preload.c \
	scroll.c \
	sprite.c \
	start.sx \
	system.c \
	workarea.c

# polygon.c isn't built: spec/ doesn't give Single_Plane's value (#386), so sl_def.h doesn't have it.
# sdk/tests/sgl_list.py builds and checks it.

# A program on the SGL face starts as SGL's start does (#269): libsgl's start file and the specs that link it
# in place of Janus's, staged beside libjanus's (sdk/cmake/libjanus.cmake)
SUPPORT_SRCS:= \
	sgl-crt0.sx

SPECS:= \
	specs/sgl-main.specs

INSTALL_HEADER_FILES:= \
	./include/:sgl.h:./sgl/ \
	./include/:sgl_macros.h:./sgl/ \
	./include/:sl_def.h:./sgl/ \
	./include/:sl_def_macros.h:./sgl/ \
	./include/:sega_bup.h:./sgl/ \
	./include/:sega_cdc.h:./sgl/ \
	./include/:sega_cdc_macros.h:./sgl/ \
	./include/:sega_gfs.h:./sgl/ \
	./include/:sega_gfs_macros.h:./sgl/ \
	./include/:sega_int.h:./sgl/ \
	./include/:sega_int_macros.h:./sgl/ \
	./include/:sega_pcm.h:./sgl/ \
	./include/:sega_snd.h:./sgl/ \
	./include/:sega_snd_macros.h:./sgl/ \
	./include/:sega_stm.h:./sgl/ \
	./include/:sega_sys.h:./sgl/ \
	./include/:sega_sys_macros.h:./sgl/ \
	./include/:sgl_cpk.h:./sgl/ \
	./include/:sgl_cpk_macros.h:./sgl/ \
	./include/:libsgl.h:./sgl/

USER_FILES:= \
	build/build.sgl.mk
