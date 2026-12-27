/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * What the camera of the A13 needs from the DMA IOMMU code besides the DMA API
 */
#ifndef __DMA_IOMMU_H
#define __DMA_IOMMU_H

#include <linux/errno.h>

struct device;

#ifdef CONFIG_IOMMU_DMA
int iommu_dma_enable_best_fit_algo(struct device *dev);
#else
static inline int iommu_dma_enable_best_fit_algo(struct device *dev)
{
	return -ENODEV;
}
#endif

#endif	/* __DMA_IOMMU_H */
