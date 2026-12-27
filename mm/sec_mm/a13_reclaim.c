// SPDX-License-Identifier: GPL-2.0
// SPDX-FileCopyrightText: The LineageOS Project
/*
 * What the A13's One UI expects beside the A18's sec_mm:
 *
 *  - /sys/kernel/mm/vmscan with mem_boost_mode and am_app_launch, which the
 *    A13's HyPer HAL and init.memory.rc use. The A18 has the same two files in
 *    /sys/kernel/sec_mm only.
 *  - the swappiness of the A13
 */

#include <linux/kobject.h>
#include <linux/mm.h>
#include <linux/sec_mm.h>
#include <linux/swap.h>
#include <linux/sysfs.h>

#define A13_SWAPPINESS	130

static struct attribute *vmscan_attrs[] = {
	&mem_boost_mode_attr.attr,
	&am_app_launch_attr.attr,
	NULL,
};

static const struct attribute_group vmscan_attr_group = {
	.attrs = vmscan_attrs,
	.name = "vmscan",
};

void __init init_a13_reclaim(void)
{
	vm_swappiness = A13_SWAPPINESS;

	if (sysfs_create_group(mm_kobj, &vmscan_attr_group))
		pr_err("sec_mm: can't create the vmscan files\n");
}
