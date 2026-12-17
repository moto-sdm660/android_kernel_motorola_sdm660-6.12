// SPDX-License-Identifier: GPL-2.0
// Copyright (c) 2017-18 Linaro Limited

#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/reboot.h>
#include <linux/reboot-mode.h>
#include <linux/regmap.h>

#define PON_SOFT_RB_SPARE		0x8f

#define GEN1_REASON_SHIFT		2
#define GEN2_REASON_SHIFT		1

#define NO_REASON_SHIFT			0

struct pm8916_pon {
	struct device *dev;
	struct regmap *regmap;
	u32 baseaddr;
	struct reboot_mode_driver reboot_mode;
	struct notifier_block reboot_nb;
	long reason_shift;
};

static int pm8916_reboot_mode_write(struct reboot_mode_driver *reboot,
				    unsigned int magic)
{
	struct pm8916_pon *pon = container_of
			(reboot, struct pm8916_pon, reboot_mode);
	int ret;

	ret = regmap_update_bits(pon->regmap,
				 pon->baseaddr + PON_SOFT_RB_SPARE,
				 GENMASK(7, pon->reason_shift),
				 magic << pon->reason_shift);
	if (ret < 0)
		dev_err(pon->dev, "update reboot mode bits failed\n");

	return ret;
}

#define PON_PS_HOLD_RST_CTL	0x5a
#define PON_PS_HOLD_RST_CTL2	0x5b
#define PON_RESET_EN		BIT(7)
#define PON_POWER_OFF_MASK	0xf
#define PON_WARM_RESET		0x01

/*
 * The bootloader may leave PS_HOLD configured for a hard reset, which also
 * powers the DDR down. Like the downstream kernels, ask for a warm reset on
 * reboot, so that RAM (and pstore with it) survives.
 */
static void pm8916_pon_set_warm_reset(struct pm8916_pon *pon)
{
	regmap_update_bits(pon->regmap, pon->baseaddr + PON_PS_HOLD_RST_CTL2,
			   PON_RESET_EN, 0);
	/* 10 sleep clock cycles, plus margin */
	udelay(500);
	regmap_update_bits(pon->regmap, pon->baseaddr + PON_PS_HOLD_RST_CTL,
			   PON_POWER_OFF_MASK, PON_WARM_RESET);
	regmap_update_bits(pon->regmap, pon->baseaddr + PON_PS_HOLD_RST_CTL2,
			   PON_RESET_EN, PON_RESET_EN);
}

static int pm8916_pon_reboot_notify(struct notifier_block *nb,
				    unsigned long action, void *data)
{
	struct pm8916_pon *pon = container_of(nb, struct pm8916_pon, reboot_nb);

	if (action == SYS_RESTART)
		pm8916_pon_set_warm_reset(pon);

	return NOTIFY_DONE;
}

static int pm8916_pon_probe(struct platform_device *pdev)
{
	struct pm8916_pon *pon;
	long reason_shift;
	int error;

	pon = devm_kzalloc(&pdev->dev, sizeof(*pon), GFP_KERNEL);
	if (!pon)
		return -ENOMEM;

	pon->dev = &pdev->dev;

	pon->regmap = dev_get_regmap(pdev->dev.parent, NULL);
	if (!pon->regmap) {
		dev_err(&pdev->dev, "failed to locate regmap\n");
		return -ENODEV;
	}

	error = of_property_read_u32(pdev->dev.of_node, "reg",
				     &pon->baseaddr);
	if (error)
		return error;

	reason_shift = (long)of_device_get_match_data(&pdev->dev);

	if (of_property_read_bool(pdev->dev.of_node, "qcom,ps-hold-warm-reset")) {
		/*
		 * Also right away: panics and watchdog bites reset without
		 * going through the reboot notifiers.
		 */
		pm8916_pon_set_warm_reset(pon);
		pon->reboot_nb.notifier_call = pm8916_pon_reboot_notify;
		/*
		 * Last: pm8941-pwrkey's reboot notifier sets the PS_HOLD
		 * reset type too, to a hard reset unless reboot=warm, and it
		 * registers after this one.
		 */
		pon->reboot_nb.priority = INT_MIN;
		error = devm_register_reboot_notifier(&pdev->dev, &pon->reboot_nb);
		if (error)
			dev_warn(&pdev->dev, "no warm reset on reboot: %d\n", error);
	}

	if (reason_shift != NO_REASON_SHIFT) {
		pon->reboot_mode.dev = &pdev->dev;
		pon->reason_shift = reason_shift;
		pon->reboot_mode.write = pm8916_reboot_mode_write;
		error = devm_reboot_mode_register(&pdev->dev, &pon->reboot_mode);
		if (error) {
			dev_err(&pdev->dev, "can't register reboot mode\n");
			return error;
		}
	}

	platform_set_drvdata(pdev, pon);

	return devm_of_platform_populate(&pdev->dev);
}

static const struct of_device_id pm8916_pon_id_table[] = {
	{ .compatible = "qcom,pm8916-pon", .data = (void *)GEN1_REASON_SHIFT },
	{ .compatible = "qcom,pm8941-pon", .data = (void *)NO_REASON_SHIFT },
	{ .compatible = "qcom,pms405-pon", .data = (void *)GEN1_REASON_SHIFT },
	{ .compatible = "qcom,pm8998-pon", .data = (void *)GEN2_REASON_SHIFT },
	{ .compatible = "qcom,pmk8350-pon", .data = (void *)GEN2_REASON_SHIFT },
	{ }
};
MODULE_DEVICE_TABLE(of, pm8916_pon_id_table);

static struct platform_driver pm8916_pon_driver = {
	.probe = pm8916_pon_probe,
	.driver = {
		.name = "pm8916-pon",
		.of_match_table = pm8916_pon_id_table,
	},
};

/*
 * Register early: the warm reset is only set once this driver has bound, and
 * a panic or a watchdog bite before that resets the SoC the way the
 * bootloader left it (a hard reset, which powers the DDR down and takes
 * pstore with it). The device appears when the SPMI bus does, 1.4 s into
 * the boot; at device_initcall time it was bound at 2.0 s.
 */
static int __init pm8916_pon_driver_init(void)
{
	return platform_driver_register(&pm8916_pon_driver);
}
subsys_initcall(pm8916_pon_driver_init);

static void __exit pm8916_pon_driver_exit(void)
{
	platform_driver_unregister(&pm8916_pon_driver);
}
module_exit(pm8916_pon_driver_exit);

MODULE_DESCRIPTION("pm8916 Power On driver");
MODULE_LICENSE("GPL v2");
