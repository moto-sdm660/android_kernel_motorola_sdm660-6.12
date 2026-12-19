// SPDX-License-Identifier: GPL-2.0-only
/*
 * CPU frequency driver for the SDM630/SDM660 Kryo clusters on top of the
 * msm-4.19 OSM clock driver (clk-cpu-osm-660.c).
 *
 * The OSM driver registers one clock per cluster and the OPPs of every CPU;
 * a policy is the set of CPUs that share a clock, and a frequency change is a
 * clk_set_rate() on it (the OSM hardware drives the PLL and, through the CPRh
 * controller, the voltage).
 *
 * The CPUs also vote for DDR bandwidth, as the downstream cpubw/memlat
 * devfreq devices did: nothing else asks the BIMC for the application
 * processor's traffic. Each policy scales its vote with its frequency
 * from the qcom,ddr-bw table of its CPU nodes (pairs of the highest CPU
 * kHz an entry covers and the peak kB/s to ask for; the last entry
 * covers everything above). The vote is active-set only, so it is gone
 * from the RPM's sleep set whenever the application processor sleeps.
 */
#include <dt-bindings/interconnect/qcom,rpm-icc.h>
#include <linux/clk.h>
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/err.h>
#include <linux/interconnect.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>
#include <linux/slab.h>

struct osm_ddr_vote {
	struct icc_path *path;
	int count;
	u32 tbl[];	/* count pairs: max kHz, peak kB/s */
};

static struct osm_ddr_vote *osm_ddr_vote_get(struct device *cpu_dev)
{
	struct osm_ddr_vote *vote;
	struct icc_path *path;
	int n;

	n = of_property_count_u32_elems(cpu_dev->of_node, "qcom,ddr-bw");
	if (n <= 0 || n % 2)
		return NULL;

	path = of_icc_get(cpu_dev, NULL);
	if (IS_ERR_OR_NULL(path)) {
		dev_warn(cpu_dev, "no DDR path, no bandwidth vote: %ld\n",
			 PTR_ERR(path));
		return NULL;
	}
	icc_set_tag(path, RPM_ACTIVE_TAG);

	vote = kzalloc(struct_size(vote, tbl, n), GFP_KERNEL);
	if (!vote) {
		icc_put(path);
		return NULL;
	}
	vote->path = path;
	vote->count = n / 2;
	of_property_read_u32_array(cpu_dev->of_node, "qcom,ddr-bw", vote->tbl, n);

	return vote;
}

static void osm_ddr_vote_set(struct osm_ddr_vote *vote, unsigned int khz)
{
	u32 kbps = 0;
	int i;

	if (!vote)
		return;

	for (i = 0; i < vote->count; i++) {
		kbps = vote->tbl[2 * i + 1];
		if (khz <= vote->tbl[2 * i])
			break;
	}

	icc_set_bw(vote->path, 0, kbps);
}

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

	/*
	 * The CPUs that share this cluster clock. Each clk_get() returns its own
	 * handle, so compare the clocks behind them, not the pointers.
	 */
	for_each_possible_cpu(cpu) {
		struct device *dev = get_cpu_device(cpu);
		struct clk *c;

		if (!dev)
			continue;
		c = clk_get(dev, NULL);
		if (!IS_ERR(c)) {
			if (clk_is_match(c, clk))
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
	policy->driver_data = osm_ddr_vote_get(cpu_dev);
	osm_ddr_vote_set(policy->driver_data, clk_get_rate(clk) / 1000);
	/* the OSM changes the corner in a few tens of microseconds */
	policy->cpuinfo.transition_latency = 100 * NSEC_PER_USEC;

	return 0;
}

static void osm_cpufreq_exit(struct cpufreq_policy *policy)
{
	struct osm_ddr_vote *vote = policy->driver_data;

	if (vote) {
		icc_put(vote->path);
		kfree(vote);
	}
	dev_pm_opp_free_cpufreq_table(get_cpu_device(policy->cpu),
				      &policy->freq_table);
	clk_put(policy->clk);
}

static int osm_cpufreq_target_index(struct cpufreq_policy *policy,
				    unsigned int index)
{
	unsigned int khz = policy->freq_table[index].frequency;
	struct osm_ddr_vote *vote = policy->driver_data;
	unsigned long old = clk_get_rate(policy->clk) / 1000;
	int ret;

	/* more bandwidth before going up, less only after coming down */
	if (khz > old)
		osm_ddr_vote_set(vote, khz);

	ret = clk_set_rate(policy->clk, (unsigned long)khz * 1000);

	osm_ddr_vote_set(vote, ret ? old : khz);

	return ret;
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
	struct device *cpu_dev = get_cpu_device(0);
	struct icc_path *path;

	/* policy init cannot defer: wait here for the interconnect providers */
	if (cpu_dev) {
		path = of_icc_get(cpu_dev, NULL);
		if (PTR_ERR(path) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		if (!IS_ERR(path))
			icc_put(path);
	}

	return cpufreq_register_driver(&osm_cpufreq_driver);
}

static struct platform_driver osm_cpufreq_platdrv = {
	.driver = { .name = "qcom-osm-cpufreq" },
	.probe = osm_cpufreq_probe,
};
builtin_platform_driver(osm_cpufreq_platdrv);
