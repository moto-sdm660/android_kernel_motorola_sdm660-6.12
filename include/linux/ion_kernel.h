/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * The msm-4.19 in-kernel ION API, provided by the ION ioctl interface on
 * top of DMA-BUF heaps (drivers/dma-buf/heaps/ion_compat.c).
 */
#ifndef _ION_KERNEL_H
#define _ION_KERNEL_H

#include <linux/dma-buf.h>
#include <linux/err.h>
#include <linux/msm_ion.h>

#if IS_ENABLED(CONFIG_DMABUF_HEAPS_ION_COMPAT)
struct dma_buf *ion_alloc(size_t len, unsigned int heap_id_mask,
			  unsigned int flags);
#else
static inline struct dma_buf *ion_alloc(size_t len, unsigned int heap_id_mask,
					unsigned int flags)
{
	return ERR_PTR(-ENOMEM);
}
#endif

#endif
