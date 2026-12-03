// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2014-2020, The Linux Foundation. All rights reserved.
 *
 * Tell the remote processors, through SMP2P, when the application processor
 * suspends and resumes, and hold a short wakeup source when they answer.
 * Port of the msm-4.19 driver of the same name.
 */
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/soc/qcom/smem_state.h>
#include <linux/suspend.h>

#define PROC_AWAKE_ID	12	/* 12th bit */
#define AWAKE_BIT	BIT(PROC_AWAKE_ID)

struct smp2p_sleepstate {
	struct qcom_smem_state *state;
	struct wakeup_source *ws;
	struct notifier_block pm_nb;
};

static int sleepstate_pm_notifier(struct notifier_block *nb,
				  unsigned long event, void *unused)
{
	struct smp2p_sleepstate *s = container_of(nb, struct smp2p_sleepstate, pm_nb);

	switch (event) {
	case PM_SUSPEND_PREPARE:
		qcom_smem_state_update_bits(s->state, AWAKE_BIT, 0);
		break;
	case PM_POST_SUSPEND:
		qcom_smem_state_update_bits(s->state, AWAKE_BIT, AWAKE_BIT);
		break;
	}

	return NOTIFY_DONE;
}

static irqreturn_t smp2p_sleepstate_handler(int irq, void *data)
{
	struct smp2p_sleepstate *s = data;

	__pm_wakeup_event(s->ws, 200);
	return IRQ_HANDLED;
}

static void smp2p_sleepstate_unregister(void *data)
{
	struct smp2p_sleepstate *s = data;

	unregister_pm_notifier(&s->pm_nb);
	wakeup_source_unregister(s->ws);
}

static int smp2p_sleepstate_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct smp2p_sleepstate *s;
	unsigned int bit;
	int irq, ret;

	s = devm_kzalloc(dev, sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;

	s->state = devm_qcom_smem_state_get(dev, NULL, &bit);
	if (IS_ERR(s->state))
		return PTR_ERR(s->state);

	irq = of_irq_get_byname(dev->of_node, "smp2p-sleepstate-in");
	if (irq <= 0)
		return irq ? irq : -EPROBE_DEFER;

	s->ws = wakeup_source_register(dev, "smp2p-sleepstate");
	if (!s->ws)
		return -ENOMEM;

	s->pm_nb.notifier_call = sleepstate_pm_notifier;
	s->pm_nb.priority = INT_MAX;
	ret = register_pm_notifier(&s->pm_nb);
	if (ret) {
		wakeup_source_unregister(s->ws);
		return dev_err_probe(dev, ret, "power state notifier\n");
	}

	ret = devm_add_action_or_reset(dev, smp2p_sleepstate_unregister, s);
	if (ret)
		return ret;

	qcom_smem_state_update_bits(s->state, AWAKE_BIT, AWAKE_BIT);

	return devm_request_threaded_irq(dev, irq, NULL, smp2p_sleepstate_handler,
					 IRQF_ONESHOT | IRQF_TRIGGER_RISING,
					 "smp2p_sleepstate", s);
}

static const struct of_device_id smp2p_slst_match_table[] = {
	{ .compatible = "qcom,smp2p-sleepstate" },
	{}
};
MODULE_DEVICE_TABLE(of, smp2p_slst_match_table);

static struct platform_driver smp2p_sleepstate_driver = {
	.probe = smp2p_sleepstate_probe,
	.driver = {
		.name = "smp2p_sleepstate",
		.of_match_table = smp2p_slst_match_table,
	},
};
module_platform_driver(smp2p_sleepstate_driver);

MODULE_DESCRIPTION("SMP2P sleep state");
MODULE_LICENSE("GPL");
