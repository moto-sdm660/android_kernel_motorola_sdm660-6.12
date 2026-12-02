// SPDX-License-Identifier: GPL-2.0-only
/*
 * KGSL GPU frequency limits the msm camera sessions request while streaming
 * (the "gpu_limit" module parameter, 0 by default): not provided by the
 * ported KGSL, and msm.c copes with a NULL limit.
 */
#include <linux/module.h>

void *kgsl_pwr_limits_add(u32 id)
{
	return NULL;
}

void kgsl_pwr_limits_del(void *limit)
{
}

int kgsl_pwr_limits_set_freq(void *limit, unsigned int freq)
{
	return 0;
}

void kgsl_pwr_limits_set_default(void *limit)
{
}
