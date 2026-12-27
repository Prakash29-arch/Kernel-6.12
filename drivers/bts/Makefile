# The vendor code has printk formats that 5.10 did not check
subdir-ccflags-y += -Wno-format -Wno-format-truncation -Wno-implicit-fallthrough

#
# Makefile for BTS device driver
#

obj-$(CONFIG_EXYNOS_BTS)        += exynos-bts.o

ifdef CONFIG_SOC_S5E3830
obj-$(CONFIG_EXYNOS_BTS)        += exynos-btsops3830.o
endif
