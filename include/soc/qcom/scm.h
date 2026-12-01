/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Downstream (msm-4.x) SCM call interface, on top of the mainline qcom_scm
 * driver, for drivers forward-ported from the msm kernels (qseecom...).
 *
 * Copyright (c) 2010-2020, The Linux Foundation. All rights reserved.
 */
#ifndef __MACH_SCM_H
#define __MACH_SCM_H

#include <linux/types.h>

#define SCM_SVC_BOOT			0x1
#define SCM_SVC_PIL			0x2
#define SCM_SVC_UTIL			0x3
#define SCM_SVC_TZ			0x4
#define SCM_SVC_IO			0x5
#define SCM_SVC_INFO			0x6
#define SCM_SVC_SSD			0x7
#define SCM_SVC_FUSE			0x8
#define SCM_SVC_PWR			0x9
#define SCM_SVC_MP			0xC
#define SCM_SVC_DCVS			0xD
#define SCM_SVC_ES			0x10
#define SCM_SVC_HDCP			0x11
#define SCM_SVC_MDTP			0x12
#define SCM_SVC_LMH			0x13
#define SCM_SVC_SMMU_PROGRAM		0x15
#define SCM_SVC_QDSS			0x16
#define SCM_SVC_TZSCHEDULER		0xFC

#define SCM_FUSE_READ			0x7
#define SCM_CMD_HDCP			0x01

#define SCM_BUFFER_SIZE(__buf)	sizeof(__buf)
#define SCM_BUFFER_PHYS(__buf)	virt_to_phys(__buf)

#define SCM_SIP_FNID(s, c) (((((s) & 0xFF) << 8) | ((c) & 0xFF)) | 0x02000000)
#define SCM_QSEEOS_FNID(s, c) (((((s) & 0xFF) << 8) | ((c) & 0xFF)) | \
			      0x32000000)
#define SCM_SVC_ID(s) (((s) & 0xFF00) >> 8)

#define MAX_SCM_ARGS 10
#define MAX_SCM_RETS 3

enum scm_arg_types {
	SCM_VAL,
	SCM_RO,
	SCM_RW,
	SCM_BUFVAL,
};

#define SCM_ARGS_IMPL(num, a, b, c, d, e, f, g, h, i, j, ...) (\
			(((a) & 0xff) << 4) | \
			(((b) & 0xff) << 6) | \
			(((c) & 0xff) << 8) | \
			(((d) & 0xff) << 10) | \
			(((e) & 0xff) << 12) | \
			(((f) & 0xff) << 14) | \
			(((g) & 0xff) << 16) | \
			(((h) & 0xff) << 18) | \
			(((i) & 0xff) << 20) | \
			(((j) & 0xff) << 22) | \
			(num & 0xffff))

#define SCM_ARGS(...) SCM_ARGS_IMPL(__VA_ARGS__, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)

/**
 * struct scm_desc
 * @arginfo: Metadata describing the arguments in args[]
 * @args: The array of arguments for the secure syscall
 * @ret: The values returned by the secure syscall
 */
struct scm_desc {
	u32 arginfo;
	u64 args[MAX_SCM_ARGS];
	u64 ret[MAX_SCM_RETS];
};

#if IS_ENABLED(CONFIG_QCOM_SCM_DOWNSTREAM_API)
int scm_call2(u32 fn_id, struct scm_desc *desc);
int scm_call2_noretry(u32 fn_id, struct scm_desc *desc);
int scm_call2_atomic(u32 fn_id, struct scm_desc *desc);
int scm_is_call_available(u32 svc_id, u32 cmd_id);
static inline bool is_scm_armv8(void) { return true; }
#else
static inline int scm_call2(u32 fn_id, struct scm_desc *desc) { return -ENODEV; }
static inline int scm_call2_noretry(u32 fn_id, struct scm_desc *desc) { return -ENODEV; }
static inline int scm_call2_atomic(u32 fn_id, struct scm_desc *desc) { return -ENODEV; }
static inline int scm_is_call_available(u32 svc_id, u32 cmd_id) { return 0; }
static inline bool is_scm_armv8(void) { return true; }
#endif

#endif
