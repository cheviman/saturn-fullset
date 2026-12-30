# -*- mode: makefile -*-

LIB_SRCS:= \
	vram_pool.c \
	sprite_vram.c \
	texture_cache.c \
	sprite_format.c \
	draw_list.c \
	draw_list_alloc.c \
	draw_list_work.c \
	draw_list_work_bus.c \
	draw_list_work_slave.c \
	sprite_turn.c \
	sprite_turn_fine.c \
	sprite_command.c \
	fade.c \
	loading.c \
	notice.c \
	window.c \
	back_lines.c \
	gradation.c \
	plane_banks.c \
	pattern_name.c \
	page_plane.c \
	cell_cache.c \
	scroll_plane.c \
	rotation_plane.c \
	text.c \
	text_cache.c \
	text_plane.c \
	text_wrap.c

INSTALL_HEADER_FILES:= \
	./:vram_pool.h:./layer2d/ \
	./:sprite_vram.h:./layer2d/ \
	./:texture_cache.h:./layer2d/ \
	./:sprite_format.h:./layer2d/ \
	./:draw_list.h:./layer2d/ \
	./:draw_list_work.h:./layer2d/ \
	./:sprite_turn.h:./layer2d/ \
	./:sprite_turn_fine.h:./layer2d/ \
	./:sprite_command.h:./layer2d/ \
	./:fade.h:./layer2d/ \
	./:loading.h:./layer2d/ \
	./:notice.h:./layer2d/ \
	./:window.h:./layer2d/ \
	./:back_lines.h:./layer2d/ \
	./:gradation.h:./layer2d/ \
	./:plane_banks.h:./layer2d/ \
	./:pattern_name.h:./layer2d/ \
	./:scroll_plane.h:./layer2d/ \
	./:page_plane.h:./layer2d/ \
	./:cell_cache.h:./layer2d/ \
	./:rotation_plane.h:./layer2d/ \
	./:text.h:./layer2d/ \
	./:text_cache.h:./layer2d/ \
	./:text_plane.h:./layer2d/

USER_FILES:= \
	build/build.layer2d.mk
