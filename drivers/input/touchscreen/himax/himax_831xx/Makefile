# SPDX-License-Identifier: GPL-2.0-only
obj-$(CONFIG_TOUCHSCREEN_HIMAX_COMMON) += himax_a13.o

himax_a13-y := himax_common.o himax_platform_SPI.o himax_ic_incell_core.o himax_ic_HX83112.o
himax_a13-$(CONFIG_TOUCHSCREEN_HIMAX_DEBUG) += himax_debug.o
himax_a13-$(CONFIG_TOUCHSCREEN_HIMAX_INSPECT) += himax_inspection.o
