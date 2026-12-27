/* SPDX-License-Identifier: GPL-2.0-only */
/* SPDX-FileCopyrightText: The LineageOS Project */
/*
 * The unrecoverable fault reports of 5.10, which 6.12 dropped from the IOMMU
 * core. The A13's drivers use them to tell which buffer a System MMU fault hit.
 */
#ifndef __LINUX_SAMSUNG_IOMMU_FAULT_H
#define __LINUX_SAMSUNG_IOMMU_FAULT_H

#include <linux/device.h>
#include <linux/types.h>

/* enum iommu_fault_reason of 5.10 */
enum iommu_fault_reason {
	IOMMU_FAULT_REASON_UNKNOWN = 0,
	IOMMU_FAULT_REASON_WALK_EABT,
	IOMMU_FAULT_REASON_PTE_FETCH,
	IOMMU_FAULT_REASON_PERMISSION,
	IOMMU_FAULT_REASON_ACCESS,
};

#define SAMSUNG_FAULT_DMA_UNRECOV	1
#define SAMSUNG_FAULT_PAGE_REQ		2

struct samsung_iommu_fault {
	__u32	type;
	struct {
		__u32	reason;
		__u64	addr;
	} event;
};

/* Return -EAGAIN to go on after the fault, anything else ends in a panic */
typedef int (*samsung_iommu_fault_handler_t)(struct samsung_iommu_fault *fault,
					     void *data);

int samsung_iommu_register_fault_handler(struct device *dev,
					 samsung_iommu_fault_handler_t handler,
					 void *data);
int samsung_iommu_unregister_fault_handler(struct device *dev);

#endif
