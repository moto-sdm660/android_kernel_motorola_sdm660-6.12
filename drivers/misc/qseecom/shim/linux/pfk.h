/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _SHIM_PFK_H
#define _SHIM_PFK_H
#include <linux/types.h>
static inline int pfk_fbe_clear_key(const unsigned char *key, size_t key_size,
		const unsigned char *salt, size_t salt_size) { return -ENODEV; }
#endif
