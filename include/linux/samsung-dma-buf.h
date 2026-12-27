/* SPDX-License-Identifier: GPL-2.0 */
/* SPDX-FileCopyrightText: The LineageOS Project */
/*
 * dma_buf_vmap() and dma_buf_vunmap() with a plain kernel address, as the
 * A13's 5.10 drivers use them. 6.12 passes a struct iosys_map and wants the
 * caller to hold the reservation lock, which the _unlocked variants take.
 */
#ifndef __LINUX_SAMSUNG_DMA_BUF_H
#define __LINUX_SAMSUNG_DMA_BUF_H

#include <linux/dma-buf.h>
#include <linux/err.h>
#include <linux/iosys-map.h>

static inline void *samsung_dma_buf_vmap(struct dma_buf *dmabuf)
{
	struct iosys_map map;
	int ret = dma_buf_vmap_unlocked(dmabuf, &map);

	return ret ? ERR_PTR(ret) : map.vaddr;
}

static inline void samsung_dma_buf_vunmap(struct dma_buf *dmabuf, void *vaddr)
{
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(vaddr);

	dma_buf_vunmap_unlocked(dmabuf, &map);
}

#endif
