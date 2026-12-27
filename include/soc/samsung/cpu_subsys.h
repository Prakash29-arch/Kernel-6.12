/* SPDX-License-Identifier: GPL-2.0 */
/* SPDX-FileCopyrightText: The LineageOS Project */
#ifndef __EXYNOS_CPU_SUBSYS_H
#define __EXYNOS_CPU_SUBSYS_H

#include <linux/cpu.h>
#include <linux/device.h>
#include <linux/sysfs.h>

/* Link in /sys/devices/system/cpu. 6.12 has no cpu_subsys.dev_root pointer. */
static inline int cpu_subsys_create_link(struct kobject *target, const char *name)
{
	struct device *root = bus_get_dev_root(&cpu_subsys);
	int ret;

	if (!root)
		return -ENODEV;

	ret = sysfs_create_link(&root->kobj, target, name);
	put_device(root);
	return ret;
}

#endif
