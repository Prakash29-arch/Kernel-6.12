# SPDX-License-Identifier: GPL-2.0

CFLAGS_sec_mm_trace.o		:= -I$(src)

obj-$(CONFIG_SEC_MM)		:= sec_mm.o
sec_mm-objs			:= sec_mm_init.o lowfile_detect.o panic_handler.o \
				   dump_tasks.o sec_mm_debug.o sec_mm_sysfs.o \
				   sec_mm_trace.o sec_mm_tune.o a13_reclaim.o
