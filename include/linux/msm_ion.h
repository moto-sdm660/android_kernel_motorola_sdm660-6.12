/* SPDX-License-Identifier: GPL-2.0-only */
/* msm-4.19 ION heap ids and flags (the msm-4.19 uapi values) */
#ifndef _MSM_ION_H
#define _MSM_ION_H

#include <linux/bits.h>

#define ION_HEAP(bit)			(1U << (bit))
#define ION_SECURE_HEAP_ID		9
#define ION_SECURE_DISPLAY_HEAP_ID	10
#define ION_QSECOM_TA_HEAP_ID		19
#define ION_CAMERA_HEAP_ID		20
#define ION_ADSP_HEAP_ID		22
#define ION_SYSTEM_HEAP_ID		25
#define ION_USER_CONTIG_HEAP_ID		26
#define ION_QSECOM_HEAP_ID		27
#define ION_AUDIO_HEAP_ID		28

/* Same bit as dma_buf_get_flags() reports for cached DMA-BUF heap buffers */
#define ION_FLAG_CACHED			BIT(0)
#define ION_FLAG_SECURE			BIT(31)

#endif
