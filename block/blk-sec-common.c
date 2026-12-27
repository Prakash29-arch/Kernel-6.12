// SPDX-License-Identifier: GPL-2.0
/*
 *  Samsung specific module in block layer
 *
 *  Copyright (C) 2021 Manjong Lee <mj0123.lee@samsung.com>
 *  Copyright (C) 2021 Junho Kim <junho89.kim@samsung.com>
 *  Copyright (C) 2021 Changheun Lee <nanich.lee@samsung.com>
 *  Copyright (C) 2021 Seunghwan Hyun <seunghwan.hyun@samsung.com>
 *  Copyright (C) 2021 Tran Xuan Nam <nam.tx2@samsung.com>
 */

#include <linux/sysfs.h>
#include <linux/module.h>
#include <linux/blk_types.h>
#include <linux/blkdev.h>
#include <linux/part_stat.h>
#include <linux/mmc/card.h>

#if IS_ENABLED(CONFIG_DRV_SAMSUNG)
#include <linux/sec_class.h>
#else
static struct class *blk_sec_class;
#endif

#include "blk-sec.h"
#include "../drivers/mmc/core/queue.h"

struct disk_info {
	/* fields related with target device itself */
	struct gendisk *gd;
	struct request_queue *queue;
};

struct device *blk_sec_dev;
EXPORT_SYMBOL(blk_sec_dev);

static struct disk_info internal_disk;
static unsigned int internal_min_size_mb = 10 * 1024; /* 10GB */

#define SECTORS2MB(x) ((x) / 2 / 1024)

#define MMC_BLOCK_MAJOR 179

static bool is_mmc_card(struct gendisk *disk)
{
	struct mmc_queue *mq = disk->queue->queuedata;
	struct mmc_card *card = mq->card;

	return card->type == MMC_TYPE_MMC;
}

static bool is_internal_disk(struct gendisk *disk)
{
	if (disk->flags & GENHD_FL_REMOVABLE)
		return false;

	if (disk->major == MMC_BLOCK_MAJOR && !is_mmc_card(disk))
		return false;

	return SECTORS2MB(get_capacity(disk)) >= internal_min_size_mb;
}

/*
 * The A18 opens every possible device number to find the disk, and does so
 * from whatever context asks first, which can be an interrupt. Here the
 * scheduler hands over the queue that it is attached to.
 */
void blk_sec_set_internal_disk(struct request_queue *q)
{
	if (internal_disk.gd || !q->disk || !is_internal_disk(q->disk))
		return;

	internal_disk.queue = q;
	internal_disk.gd = q->disk;
}

static inline void clear_internal_disk_info(void)
{
	internal_disk.gd = NULL;
	internal_disk.queue = NULL;
}

struct gendisk *blk_sec_internal_disk(void)
{
	return internal_disk.gd;
}
EXPORT_SYMBOL(blk_sec_internal_disk);

static int blk_sec_uevent(const struct device *dev, struct kobj_uevent_env *env)
{
	return add_uevent_var(env, "DEVNAME=%s", dev->kobj.name);
}

static struct device_type blk_sec_type = {
	.uevent = blk_sec_uevent,
};

static const struct attribute *blk_sec_attrs[] = {
	NULL,
};

static struct kobject *blk_sec_kobj;

static int __init blk_sec_common_init(void)
{
#if IS_ENABLED(CONFIG_DRV_SAMSUNG)
	blk_sec_dev = sec_device_create(NULL, "blk_sec");
	if (IS_ERR(blk_sec_dev)) {
		pr_err("%s: Failed to create blk_sec device\n", __func__);
		return PTR_ERR(blk_sec_dev);
	}
#else
	blk_sec_class = class_create("blk_sec");
	if (IS_ERR(blk_sec_class)) {
		pr_err("%s: couldn't create blk_sec class\n", __func__);
		return PTR_ERR(blk_sec_class);
	}

	blk_sec_dev = device_create(blk_sec_class, NULL, MKDEV(0, 0), NULL, "blk_sec");
	if (IS_ERR(blk_sec_dev)) {
		pr_err("%s: Failed to create blk_sec device\n", __func__);
		class_destroy(blk_sec_class);
		return PTR_ERR(blk_sec_dev);
	}
#endif

	blk_sec_dev->type = &blk_sec_type;

	blk_sec_kobj = kobject_create_and_add("blk_sec", kernel_kobj);
	if (!blk_sec_kobj)
		goto destroy_device;
	if (sysfs_create_files(blk_sec_kobj, blk_sec_attrs)) {
		kobject_put(blk_sec_kobj);
		goto destroy_device;
	}

	return 0;

destroy_device:
#if IS_ENABLED(CONFIG_DRV_SAMSUNG)
	sec_device_destroy(blk_sec_dev->devt);
#else
	device_destroy(blk_sec_class, MKDEV(0, 0));
	class_destroy(blk_sec_class);
#endif
	return -ENOMEM;
}

static void __exit blk_sec_common_exit(void)
{
#if IS_ENABLED(CONFIG_DRV_SAMSUNG)
	sec_device_destroy(blk_sec_dev->devt);
#else
	device_destroy(blk_sec_class, MKDEV(0, 0));
	class_destroy(blk_sec_class);
#endif
	sysfs_remove_files(blk_sec_kobj, blk_sec_attrs);
	kobject_put(blk_sec_kobj);

	clear_internal_disk_info();
}

module_init(blk_sec_common_init);
module_exit(blk_sec_common_exit);
MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Changheun Lee <nanich.lee@samsung.com>");
MODULE_DESCRIPTION("Samsung specific module in block layer");
MODULE_VERSION("1.0");
