# The vendor code has printk formats that 5.10 did not check
subdir-ccflags-y += -Wno-format -Wno-format-truncation -Wno-implicit-fallthrough

# Exynos DEVFREQ Drivers
obj-$(CONFIG_ARM_EXYNOS_DEVFREQ)		+= exynos_devfreq.o
exynos_devfreq-$(CONFIG_ARM_EXYNOS_DEVFREQ)	+= exynos-devfreq.o governor_simpleinteractive.o
