/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * msm-4.x subsystem restart notifications, on top of the mainline
 * remoteproc SSR notifiers (see drivers/remoteproc/qcom_msm_subsys.c), for
 * drivers ported from msm-4.19.
 */
#ifndef _SUBSYS_NOTIFIER_H
#define _SUBSYS_NOTIFIER_H

#include <linux/err.h>
#include <linux/notifier.h>

enum subsys_notif_type {
	SUBSYS_BEFORE_SHUTDOWN,
	SUBSYS_AFTER_SHUTDOWN,
	SUBSYS_BEFORE_POWERUP,
	SUBSYS_AFTER_POWERUP,
	SUBSYS_BEFORE_AUTH_AND_RESET,
	SUBSYS_RAMDUMP_NOTIFICATION,
	SUBSYS_POWERUP_FAILURE,
	SUBSYS_PROXY_VOTE,
	SUBSYS_PROXY_UNVOTE,
	SUBSYS_SOC_RESET,
	SUBSYS_NOTIF_TYPE_COUNT
};

#if IS_ENABLED(CONFIG_QCOM_MSM_SUBSYS_COMPAT)
void *subsys_notif_register_notifier(const char *subsys_name,
				     struct notifier_block *nb);
int subsys_notif_unregister_notifier(void *subsys_handle,
				     struct notifier_block *nb);
#else
static inline void *subsys_notif_register_notifier(const char *subsys_name,
						   struct notifier_block *nb)
{
	return ERR_PTR(-ENODEV);
}

static inline int subsys_notif_unregister_notifier(void *subsys_handle,
						   struct notifier_block *nb)
{
	return -ENODEV;
}
#endif

#endif
