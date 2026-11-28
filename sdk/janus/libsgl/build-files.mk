# -*- mode: makefile -*-

LIB_SRCS:= \
	interface_check.c \
	math.c \
	scroll.c \
	system.c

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
	./include/:sgl_cpk_macros.h:./sgl/

USER_FILES:= \
	build/build.sgl.mk
