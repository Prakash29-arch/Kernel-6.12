/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Samsung's additions to the PL330 driver, used by drivers/dma/samsung-dma.c
 *
 * Copyright (C) 2010 Samsung Electronics Co. Ltd.
 */

#ifndef __AMBA_PL330_H_
#define __AMBA_PL330_H_

#include <linux/dmaengine.h>

struct dma_async_tx_descriptor *__pl330_prep_dma_cyclic(
		struct dma_chan *chan, dma_addr_t dma_addr, size_t len,
		size_t period_len, enum dma_transfer_direction direction,
		unsigned long flags, void *context);
int pl330_dma_getposition(struct dma_chan *chan,
			  dma_addr_t *src, dma_addr_t *dst);
int pl330_dma_debug(struct dma_chan *chan);

#endif /* __AMBA_PL330_H_ */
