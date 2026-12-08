# -*- mode: makefile -*-

LIB_SRCS:= \
	task_list.c

INSTALL_HEADER_FILES:= \
	./:task_list.h:./task/

USER_FILES:= \
	build/build.task.mk
