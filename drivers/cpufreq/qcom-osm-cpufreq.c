// SPDX-License-Identifier: GPL-2.0-only
/*
 * CPU frequency driver for the SDM630/SDM660 Kryo clusters on top of the
 * msm-4.19 OSM clock driver (clk-cpu-osm-660.c).
 *
 * The OSM driver registers one clock per cluster and the OPPs of every CPU;
 * a policy is the set of CPUs that share a clock, and a frequency change is a
 * clk_set_rate() on it (the OSM hardware drives the PLL and, through the CPRh
 * controller, the voltage).
 */
#include <linux/clk.h>
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/err.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>

static int osm_cpufreq_init(struct cpufreq_policy *policy)
{
	struct device *cpu_dev = get_cpu_device(policy->cpu);
	struct cpufreq_frequency_table *table;
	struct clk *clk;
	int cpu, ret;

	if (!cpu_dev)
		return -ENODEV;

	clk = clk_get(cpu_dev, NULL);
	if (IS_ERR(clk))
		return PTR_ERR(clk);

	/* the CPUs that share this cluster clock */
	for_each_possible_cpu(cpu) {
		struct device *dev = get_cpu_device(cpu);
		struct clk *c;

		if (!dev)
			continue;
		c = clk_get(dev, NULL);
		if (!IS_ERR(c)) {
			if (c == clk)
				cpumask_set_cpu(cpu, policy->cpus);
			clk_put(c);
		}
	}

	ret = dev_pm_opp_init_cpufreq_table(cpu_dev, &table);
	if (ret) {
		dev_err(cpu_dev, "no OPP table, ret=%d\n", ret);
		clk_put(clk);
		return ret;
	}

	policy->clk = clk;
	policy->freq_table = table;
	/* the OSM changes the corner in a few tens of microseconds */
	policy->cpuinfo.transition_latency = 100 * NSEC_PER_USEC;

	return 0;
}

static void osm_cpufreq_exit(struct cpufreq_policy *policy)
{
	dev_pm_opp_free_cpufreq_table(get_cpu_device(policy->cpu),
				      &policy->freq_table);
	clk_put(policy->clk);
}

static int osm_cpufreq_target_index(struct cpufreq_policy *policy,
				    unsigned int index)
{
	return clk_set_rate(policy->clk,
			    (unsigned long)policy->freq_table[index].frequency * 1000);
}

static struct cpufreq_driver osm_cpufreq_driver = {
	.name		= "qcom-osm-cpufreq",
	.flags		= CPUFREQ_NEED_INITIAL_FREQ_CHECK |
			  CPUFREQ_HAVE_GOVERNOR_PER_POLICY |
			  CPUFREQ_IS_COOLING_DEV,
	.init		= osm_cpufreq_init,
	.exit		= osm_cpufreq_exit,
	.verify		= cpufreq_generic_frequency_table_verify,
	.target_index	= osm_cpufreq_target_index,
	.get		= cpufreq_generic_get,
	.attr		= cpufreq_generic_attr,
};

static int osm_cpufreq_probe(struct platform_device *pdev)
{
	return cpufreq_register_driver(&osm_cpufreq_driver);
}

static struct platform_driver osm_cpufreq_platdrv = {
	.driver = { .name = "qcom-osm-cpufreq" },
	.probe = osm_cpufreq_probe,
};
builtin_platform_driver(osm_cpufreq_platdrv);
