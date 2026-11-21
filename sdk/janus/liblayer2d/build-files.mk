# -*- mode: makefile -*-

LIB_SRCS:= \
	vram_pool.c \
	sprite_vram.c \
	draw_list.c

INSTALL_HEADER_FILES:= \
	./:vram_pool.h:./layer2d/ \
	./:sprite_vram.h:./layer2d/ \
	./:draw_list.h:./layer2d/

USER_FILES:= \
	build/build.layer2d.mk
