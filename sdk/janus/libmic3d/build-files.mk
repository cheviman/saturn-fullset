# -*- mode: makefile -*-

LIB_SRCS:= \
	batch.c \
	bones.c \
	bones_faces.sx \
	bones_scene.c \
	camera.c \
	cull.c \
	display.c \
	fixed.c \
	frames.c \
	gst.c \
	lamp.c \
	level.c \
	light.c \
	light_point.c \
	mic3d.c \
	model_draw.c \
	occlude.c \
	render.c \
	shade.c \
	slave.c \
	sort.c \
	state.c \
	subdivide_auto.c \
	texture_need.c \
	texture_set.c \
	tlist.c

INSTALL_HEADER_FILES:= \
	./mic3d/:bones.h:./mic3d/ \
	./mic3d/:config.h:./mic3d/ \
	./mic3d/:mac_row.h:./mic3d/ \
	./mic3d/:sizes.h:./mic3d/ \
	./mic3d/:types.h:./mic3d/ \
	./mic3d/:workarea.h:./mic3d/ \
	./mic3d/:shade_rules.h:./mic3d/ \
	./mic3d/:model_draw.h:./mic3d/ \
	./mic3d/:texture_set.h:./mic3d/ \
	./mic3d/:subdivide_auto.h:./mic3d/ \
	./:mic3d.h:./ \

USER_FILES:= \
	build/build.mic3d.mk
