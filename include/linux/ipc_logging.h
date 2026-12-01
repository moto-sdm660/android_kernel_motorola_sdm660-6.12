/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * msm-4.x IPC logging API, stubbed: the drivers ported from msm-4.19 (SPS,
 * IPA v2) log through it, and these kernels have no IPC logging. Messages
 * that matter also go to the kernel log.
 */
#ifndef _IPC_LOGGING_H
#define _IPC_LOGGING_H

#include <linux/errno.h>
#include <linux/types.h>

static inline void *ipc_log_context_create(int max_num_pages,
					   const char *modname,
					   uint16_t user_version)
{
	return NULL;
}

static inline int ipc_log_context_destroy(void *ctxt)
{
	return 0;
}

static inline __printf(2, 3) int ipc_log_string(void *ilctxt,
						const char *fmt, ...)
{
	return -EINVAL;
}

#endif
