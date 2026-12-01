/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * The msm-kernel ramdump interface, as the 5.15 wlan platform drivers use
 * it. There is no ramdump driver here, so collecting a dump is a no-op.
 */
#ifndef _QCOM_RAMDUMP_HEADER
#define _QCOM_RAMDUMP_HEADER

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/list.h>
#include <linux/types.h>

struct qcom_dump_segment {
	struct list_head node;
	dma_addr_t da;
	void *va;
	size_t size;
};

static inline bool dump_enabled(void)
{
	return false;
}

static inline int qcom_dump(struct list_head *head, struct device *dev)
{
	return -ENODEV;
}

static inline int qcom_elf_dump(struct list_head *head, struct device *dev,
				unsigned char class)
{
	return -ENODEV;
}

#endif
