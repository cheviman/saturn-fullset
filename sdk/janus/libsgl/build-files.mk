# -*- mode: makefile -*-

LIB_SRCS:= \
	event.c \
	interface_check.c \
	list.c \
	math.c \
	perspective.c \
	polygon.c \
	preload.c \
	scroll.c \
	sprite.c \
	start.sx \
	system.c \
	workarea.c

# A program on the SGL face starts as SGL's start does (#269): libsgl's start file and the specs that link it
# in place of Janus's, staged beside libjanus's (sdk/cmake/libjanus.cmake)
SUPPORT_SRCS:= \
	sgl-crt0.sx

# sgl.x, the link check sgl-main.specs adds (#533), goes where the specs go: lib/, where gcc's -B finds both
SPECS:= \
	specs/sgl-main.specs \
	ldscripts/sgl.x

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
