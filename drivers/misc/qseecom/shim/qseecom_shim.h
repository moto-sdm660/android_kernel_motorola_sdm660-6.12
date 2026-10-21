/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Glue for building the msm-4.19 qseecom driver on 6.1: the msm-only APIs it
 * calls, reduced to what an SDM630 needs (no SHM bridge, no ICE, no msm_bus).
 */
#ifndef _QSEECOM_SHIM_H
#define _QSEECOM_SHIM_H

#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/dma-buf.h>
#include <linux/dma-map-ops.h>
#include <linux/iosys-map.h>
#include <linux/slab.h>
#include <linux/io.h>
#include <asm/cacheflush.h>

/* arm64 msm cache maintenance */
#define dmac_flush_range(s, e) \
	dcache_clean_inval_poc((unsigned long)(s), (unsigned long)(e))

/* msm ION exposed the whole buffer through kmap(0) */
static inline void *qseecom_shim_kmap(struct dma_buf *dmabuf)
{
	struct iosys_map map;

	if (dma_buf_vmap_unlocked(dmabuf, &map))
		return NULL;
	return map.vaddr;
}

static inline void qseecom_shim_kunmap(struct dma_buf *dmabuf, void *vaddr)
{
	struct iosys_map map = IOSYS_MAP_INIT_VADDR(vaddr);

	dma_buf_vunmap_unlocked(dmabuf, &map);
}
#define dma_buf_kmap(dmabuf, page)		qseecom_shim_kmap(dmabuf)
#define dma_buf_kunmap(dmabuf, page, vaddr)	qseecom_shim_kunmap(dmabuf, vaddr)

/* Only used for secure (ION_FLAG_SECURE) buffers, which nothing allocates */
#define dma_buf_set_destructor(dmabuf, fn, data)	do { } while (0)

/* copy_in_user() went away in 5.10 */
#include <linux/uaccess.h>
static inline unsigned long qseecom_shim_copy_in_user(void __user *to,
		const void __user *from, unsigned long n)
{
	void *buf = kmalloc(n, GFP_KERNEL);

	if (!buf)
		return n;
	if (copy_from_user(buf, from, n)) {
		kfree(buf);
		return n;
	}
	n = copy_to_user(to, buf, n);
	kfree(buf);
	return n;
}
#define copy_in_user qseecom_shim_copy_in_user

/* secure_buffer.h */
#ifndef PERM_READ
#define PERM_READ	0x4
#define PERM_WRITE	0x2
#endif
static inline int msm_secure_get_vmid_perms(u32 vmid)
{
	return PERM_READ | PERM_WRITE;
}

#endif
