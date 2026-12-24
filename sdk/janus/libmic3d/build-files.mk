# -*- mode: makefile -*-

LIB_SRCS:= \
	camera.c \
	cull.c \
	display.c \
	gst.c \
	lamp.c \
	level.c \
	light.c \
	mic3d.c \
	model_draw.c \
	occlude.c \
	points_dsp.c \
	render.c \
	shade.c \
	slave.c \
	sort.c \
	state.c \
	tlist.c

INSTALL_HEADER_FILES:= \
	./mic3d/:config.h:./mic3d/ \
	./mic3d/:sizes.h:./mic3d/ \
	./mic3d/:types.h:./mic3d/ \
	./mic3d/:workarea.h:./mic3d/ \
	./mic3d/:shade_rules.h:./mic3d/ \
	./mic3d/:model_draw.h:./mic3d/ \
	./mic3d/:points_dsp.h:./mic3d/ \
	./:mic3d.h:./ \

USER_FILES:= \
	build/build.mic3d.mk
