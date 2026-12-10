// SPDX-License-Identifier: GPL-2.0-only
/*
 * A regulator that is a power domain: the msm camera drivers switch the
 * CAMSS GDSCs with regulator_enable("gdscr"), while the mainline GDSC driver
 * only offers them as genpd domains. One device per domain (power-domains in
 * the DT), enabled through runtime PM.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/machine.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/pm_domain.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>

struct genpd_reg {
	struct device *dev;
	struct regulator_desc desc;
	bool on;
	bool hw_mode;
};

static int genpd_reg_enable(struct regulator_dev *rdev)
{
	struct genpd_reg *g = rdev_get_drvdata(rdev);
	int ret = pm_runtime_resume_and_get(g->dev);

	if (!ret)
		g->on = true;
	return ret;
}

static int genpd_reg_disable(struct regulator_dev *rdev)
{
	struct genpd_reg *g = rdev_get_drvdata(rdev);

	/* never leave a powered off domain to the hardware */
	if (g->hw_mode && !dev_pm_genpd_set_hwmode(g->dev, false))
		g->hw_mode = false;
	g->on = false;
	return pm_runtime_put_sync(g->dev);
}

static int genpd_reg_is_enabled(struct regulator_dev *rdev)
{
	struct genpd_reg *g = rdev_get_drvdata(rdev);

	return g->on;
}

/*
 * msm-4.19 GDSC regulators: REGULATOR_MODE_FAST hands the GDSC to its HW
 * trigger (the block's firmware power collapses it), NORMAL takes it back.
 */
static int genpd_reg_set_mode(struct regulator_dev *rdev, unsigned int mode)
{
	struct genpd_reg *g = rdev_get_drvdata(rdev);
	bool hw = mode == REGULATOR_MODE_FAST;
	int ret;

	ret = dev_pm_genpd_set_hwmode(g->dev, hw);
	if (ret) {
		dev_err(g->dev, "%s HW mode: %d\n", hw ? "enter" : "leave", ret);
		return ret;
	}
	g->hw_mode = hw;
	return 0;
}

static unsigned int genpd_reg_get_mode(struct regulator_dev *rdev)
{
	struct genpd_reg *g = rdev_get_drvdata(rdev);

	return g->hw_mode ? REGULATOR_MODE_FAST : REGULATOR_MODE_NORMAL;
}

static const struct regulator_ops genpd_reg_ops = {
	.enable = genpd_reg_enable,
	.disable = genpd_reg_disable,
	.is_enabled = genpd_reg_is_enabled,
	.set_mode = genpd_reg_set_mode,
	.get_mode = genpd_reg_get_mode,
};

static int genpd_reg_probe(struct platform_device *pdev)
{
	struct regulator_config cfg = { };
	struct regulator_init_data *init;
	struct regulator_dev *rdev;
	struct genpd_reg *g;

	g = devm_kzalloc(&pdev->dev, sizeof(*g), GFP_KERNEL);
	if (!g)
		return -ENOMEM;
	g->dev = &pdev->dev;

	init = of_get_regulator_init_data(&pdev->dev, pdev->dev.of_node, &g->desc);
	if (!init)
		return -EINVAL;
	g->desc.name = init->constraints.name ?: dev_name(&pdev->dev);
	g->desc.type = REGULATOR_VOLTAGE;
	g->desc.owner = THIS_MODULE;
	g->desc.ops = &genpd_reg_ops;
	/* the camera drivers switch the mode without any DT constraint */
	init->constraints.valid_ops_mask |= REGULATOR_CHANGE_MODE;
	init->constraints.valid_modes_mask |= REGULATOR_MODE_NORMAL |
					      REGULATOR_MODE_FAST;

	pm_runtime_enable(&pdev->dev);

	cfg.dev = &pdev->dev;
	cfg.init_data = init;
	cfg.driver_data = g;
	cfg.of_node = pdev->dev.of_node;
	rdev = devm_regulator_register(&pdev->dev, &g->desc, &cfg);
	if (IS_ERR(rdev)) {
		pm_runtime_disable(&pdev->dev);
		return PTR_ERR(rdev);
	}
	return 0;
}

static void genpd_reg_remove(struct platform_device *pdev)
{
	pm_runtime_disable(&pdev->dev);
}

static const struct of_device_id genpd_reg_of_match[] = {
	{ .compatible = "payton,genpd-regulator" },
	{ }
};

static struct platform_driver genpd_reg_driver = {
	.probe = genpd_reg_probe,
	.remove = genpd_reg_remove,
	.driver = {
		.name = "genpd-regulator",
		.of_match_table = genpd_reg_of_match,
	},
};
module_platform_driver(genpd_reg_driver);
MODULE_DESCRIPTION("Regulator on top of a power domain (GDSC)");
MODULE_LICENSE("GPL");
