/* SPDX-License-Identifier: GPL-2.0 */
/* SPDX-FileCopyrightText: The LineageOS Project */
#ifndef _LOOP_BACKING_H
#define _LOOP_BACKING_H

struct block_device;
struct file;

#if IS_BUILTIN(CONFIG_BLK_DEV_LOOP)
struct file *loop_backing_file(struct block_device *bdev);
#else
static inline struct file *loop_backing_file(struct block_device *bdev)
{
	return NULL;
}
#endif

#endif /* _LOOP_BACKING_H */
