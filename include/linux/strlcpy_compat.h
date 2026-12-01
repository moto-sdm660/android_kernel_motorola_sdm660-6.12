/* SPDX-License-Identifier: GPL-2.0 */
/*
 * strlcpy() was removed in 6.8. The Qualcomm techpack drivers (qcacld-3.0,
 * icnss2, cnss) still use it and rely on its return value (the length of
 * the source), so keep the old semantics for them. Force-included by their
 * Kbuild files; mainline code must use strscpy().
 */
#ifndef _LINUX_STRLCPY_COMPAT_H
#define _LINUX_STRLCPY_COMPAT_H

#include <linux/string.h>

static inline size_t strlcpy(char *dest, const char *src, size_t size)
{
	size_t ret = strlen(src);

	if (size) {
		size_t len = (ret >= size) ? size - 1 : ret;

		memcpy(dest, src, len);
		dest[len] = '\0';
	}
	return ret;
}
#endif
