/* SPDX-License-Identifier: GPL-2.0-only */
/* msm-4.19 ION heap ids and flags (the msm-4.19 uapi values) */
#ifndef _MSM_ION_H
#define _MSM_ION_H

#include <linux/bits.h>
#include <linux/errno.h>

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
#define ION_FLAG_CP_TOUCH		(1U << 17)
#define ION_FLAG_CP_BITSTREAM		(1U << 18)
#define ION_FLAG_CP_PIXEL		(1U << 19)
#define ION_FLAG_CP_NON_PIXEL		(1U << 20)
#define ION_FLAG_CP_CAMERA		(1U << 21)
#define ION_FLAG_CP_HLOS		(1U << 22)
#define ION_FLAG_CP_SPSS_SP		(1U << 23)
#define ION_FLAG_CP_SPSS_SP_SHARED	(1U << 24)
#define ION_FLAG_CP_SEC_DISPLAY		(1U << 25)
#define ION_FLAG_CP_APP			(1U << 26)
#define ION_FLAG_CP_CAMERA_PREVIEW	(1U << 27)
#define ION_FLAG_CP_SPSS_HLOS_SHARED	(1U << 30)

/* secure (content protection) buffers are not supported: no VM lists */
static inline int ion_get_flags_num_vm_elems(unsigned int flags) { return 0; }
static inline int ion_populate_vm_list(unsigned long flags, unsigned int *vm_list,
				       int nelems) { return -EINVAL; }

#endif
