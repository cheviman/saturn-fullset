# -*- mode: makefile -*-

LIB_SRCS:= \
	frame.c \
	shapes.c \
	text.c \
	font_cache.c \
	sprite.c \
	buttons.c \
	sound.c \
	sound_release.c \
	music.c \
	animation.c \
	tile_map.c \
	screen_window.c \
	rotation_map.c \
	loading_screen.c \
	collision.c \
	actions.c \
	scene.c

INSTALL_HEADER_FILES:= \
	./:game2d.h:./game2d/

USER_FILES:= \
	build/build.game2d.mk
