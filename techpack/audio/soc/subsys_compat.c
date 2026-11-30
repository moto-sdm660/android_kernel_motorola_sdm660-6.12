// SPDX-License-Identifier: GPL-2.0-only
/*
 * msm-4.x subsystem_get()/subsystem_put() for the audio techpack, on top of
 * the mainline remoteproc ADSP (qcom,sdm660-adsp-pas) and modem.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/err.h>
#include <linux/remoteproc.h>
#include <linux/audio_k612_compat.h>

static struct rproc *subsys_find(const char *name)
{
	const char *compat;
	struct device_node *np;
	struct rproc *rproc;

	if (!strcmp(name, "adsp"))
		compat = "qcom,sdm660-adsp-pas";
	else if (!strcmp(name, "modem"))
		compat = "qcom,sdm660-mss-pil";
	else
		return ERR_PTR(-ENODEV);

	np = of_find_compatible_node(NULL, NULL, compat);
	if (!np)
		return ERR_PTR(-ENODEV);
	rproc = rproc_get_by_phandle(np->phandle);
	of_node_put(np);
	return rproc ? rproc : ERR_PTR(-EPROBE_DEFER);
}

void *subsystem_get(const char *name)
{
	struct rproc *rproc = subsys_find(name);
	int ret;

	if (IS_ERR(rproc))
		return rproc;
	ret = rproc_boot(rproc);
	if (ret) {
		rproc_put(rproc);
		return ERR_PTR(ret);
	}
	return rproc;
}
EXPORT_SYMBOL_GPL(subsystem_get);

void *subsystem_get_with_fwname(const char *name, const char *fw_name)
{
	return subsystem_get(name);
}
EXPORT_SYMBOL_GPL(subsystem_get_with_fwname);

void subsystem_put(void *subsys)
{
	struct rproc *rproc = subsys;

	if (IS_ERR_OR_NULL(rproc))
		return;
	rproc_shutdown(rproc);
	rproc_put(rproc);
}
EXPORT_SYMBOL_GPL(subsystem_put);

int subsystem_restart_dev(void *subsys)
{
	struct rproc *rproc = subsys;

	if (IS_ERR_OR_NULL(rproc))
		return -EINVAL;
	rproc_report_crash(rproc, RPROC_FATAL_ERROR);
	return 0;
}
EXPORT_SYMBOL_GPL(subsystem_restart_dev);

/*
 * Hooks of msm-4.x drivers the audio techpack calls into that have no
 * counterpart here (HDMI/DP audio, camera AV timer, MPM wakeup).
 */
#include <linux/msm_ext_display.h>
#include <linux/pinctrl/qcom-pinctrl.h>
#include <media/msmb_isp.h>

int msm_gpio_mpm_wake_set(unsigned int gpio, bool enable)
{
	return 0;
}
EXPORT_SYMBOL_GPL(msm_gpio_mpm_wake_set);

int msm_ext_disp_register_audio_codec(struct platform_device *pdev,
				      struct msm_ext_disp_audio_codec_ops *ops)
{
	return -ENODEV;
}
EXPORT_SYMBOL_GPL(msm_ext_disp_register_audio_codec);

int msm_ext_disp_select_audio_codec(struct platform_device *pdev,
				    struct msm_ext_disp_codec_id *codec)
{
	return -ENODEV;
}
EXPORT_SYMBOL_GPL(msm_ext_disp_select_audio_codec);

void msm_isp_set_avtimer_fptr(struct avtimer_fptr_t avtimer_func)
{
}
EXPORT_SYMBOL_GPL(msm_isp_set_avtimer_fptr);
