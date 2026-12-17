// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) 2013, The Linux Foundation. All rights reserved.
 */

#include <linux/delay.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/reboot.h>
#include <linux/pm.h>

static void __iomem *msm_ps_hold;
static bool msm_scm_ps_hold;

static int do_msm_poweroff(struct sys_off_data *data)
{
	writel(0, msm_ps_hold);
	mdelay(10000);

	return NOTIFY_DONE;
}

/*
 * PSCI SYSTEM_RESET (priority 129) is always a cold reset on these
 * firmwares. For reboot=warm, drop PS_HOLD ourselves first: the PMIC then
 * does the warm reset pm8941-pwrkey configured, and DDR keeps pstore.
 */
static int do_msm_warm_restart(struct sys_off_data *data)
{
	if (reboot_mode != REBOOT_WARM)
		return NOTIFY_DONE;

	/*
	 * As msm-4.x: through TrustZone first (on SDM630 PSCI SYSTEM_RESET
	 * sets the PMIC up for a hard reset, this call does not), then the
	 * register itself, in case the call returns.
	 */
	if (IS_REACHABLE(CONFIG_QCOM_SCM) && msm_scm_ps_hold)
		qcom_scm_deassert_ps_hold();

	return do_msm_poweroff(data);
}

static int msm_restart_probe(struct platform_device *pdev)
{
	msm_ps_hold = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(msm_ps_hold))
		return PTR_ERR(msm_ps_hold);

	if (IS_REACHABLE(CONFIG_QCOM_SCM)) {
		if (!qcom_scm_is_available())
			return -EPROBE_DEFER;
		msm_scm_ps_hold = qcom_scm_deassert_ps_hold_available();
	}
	if (reboot_mode == REBOOT_WARM)
		dev_info(&pdev->dev, "warm restarts drop PS_HOLD%s\n",
			 msm_scm_ps_hold ? " through TrustZone" : "");

	devm_register_sys_off_handler(&pdev->dev, SYS_OFF_MODE_RESTART,
				      130, do_msm_warm_restart, NULL);
	devm_register_sys_off_handler(&pdev->dev, SYS_OFF_MODE_RESTART,
				      128, do_msm_poweroff, NULL);

	devm_register_sys_off_handler(&pdev->dev, SYS_OFF_MODE_POWER_OFF,
				      SYS_OFF_PRIO_DEFAULT, do_msm_poweroff,
				      NULL);

	return 0;
}

static const struct of_device_id of_msm_restart_match[] = {
	{ .compatible = "qcom,pshold", },
	{},
};
MODULE_DEVICE_TABLE(of, of_msm_restart_match);

static struct platform_driver msm_restart_driver = {
	.probe = msm_restart_probe,
	.driver = {
		.name = "msm-restart",
		.of_match_table = of_match_ptr(of_msm_restart_match),
	},
};
builtin_platform_driver(msm_restart_driver);
