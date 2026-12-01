/* SPDX-License-Identifier: GPL-2.0-only */
/* msm-4.x subsystem restart API subset, see subsystem_notif.h */
#ifndef __SUBSYS_RESTART_H
#define __SUBSYS_RESTART_H

#include <linux/platform_device.h>
#include <soc/qcom/subsystem_notif.h>

#define SUBSYS_MODEM	"modem"

enum crash_status {
	CRASH_STATUS_NO_CRASH = 0,
	CRASH_STATUS_ERR_FATAL,
	CRASH_STATUS_WDOG_BITE,
};

struct notif_data {
	enum crash_status crashed;
	int enable_ramdump;
	int enable_mini_ramdumps;
	bool no_auth;
	struct platform_device *pdev;
};

#endif
