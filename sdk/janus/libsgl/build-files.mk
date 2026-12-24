# -*- mode: makefile -*-

LIB_SRCS:= \
	cdc.c \
	cpk.c \
	event.c \
	gfs.c \
	interface_check.c \
	list.c \
	math.c \
	pcm.c \
	peripheral.c \
	perspective.c \
	polygon.c \
	print.c \
	scroll.c \
	smpc.c \
	snd.c \
	sprite.c \
	start.c \
	system.c \
	transfer.c \
	workarea.c

# A program on the SGL face starts through Janus's start with SGL's description of it (start.c, #583): no start
# file of libsgl's own. sgl-layout.o is no start file either: sgl-main.specs links it for its one symbol, SGL's system
# area's start, which sgl.x and satsym read (#552), staged in lib/ as janus-crt0 is.
SUPPORT_SRCS:= \
	sgl-layout.sx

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
