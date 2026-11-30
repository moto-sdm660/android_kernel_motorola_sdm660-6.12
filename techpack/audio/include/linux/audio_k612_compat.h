/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Compatibility of the msm-4.19 audio techpack with 6.12: the kernel APIs the
 * techpack uses that were removed or renamed between 4.19 and 6.12.
 * Force-included by techpack/audio/Makefile for the whole techpack.
 */
#ifndef _AUDIO_K612_COMPAT_H
#define _AUDIO_K612_COMPAT_H

#include <linux/kconfig.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/of_device.h>
#include <linux/compat.h>
#include <linux/uaccess.h>
#include <linux/gpio/driver.h>
#include <linux/pinctrl/consumer.h>
#include <linux/pinctrl/pinctrl.h>
#include <linux/pm_qos.h>
#include <linux/time64.h>
#include <linux/ktime.h>
#include <linux/timekeeping.h>
#include <linux/strlcpy_compat.h>
#include <linux/dma-mapping.h>
#include <linux/dma-buf.h>
#include <linux/iosys-map.h>
#include <sound/core.h>
#include <sound/pcm.h>

#ifndef VERIFY_WRITE
#define VERIFY_READ	0
#define VERIFY_WRITE	1
#endif


#define kzfree(p)	kfree_sensitive(p)

/* old time structures */
#define timeval		__kernel_old_timeval
#define timespec	timespec64
#define ktime_to_timespec(k)	ktime_to_timespec64(k)
#define getnstimeofday(ts)	ktime_get_real_ts64(ts)
#define do_gettimeofday(tv)	do { \
		struct timespec64 __ts; ktime_get_real_ts64(&__ts); \
		(tv)->tv_sec = __ts.tv_sec; \
		(tv)->tv_usec = __ts.tv_nsec / NSEC_PER_USEC; } while (0)

/* pm_qos (CPU DMA latency) became cpu_latency_qos */
#ifndef PM_QOS_CPU_DMA_LATENCY
#define PM_QOS_CPU_DMA_LATENCY	0
#endif

#define pm_qos_add_request(req, class, value)	cpu_latency_qos_add_request(req, value)
#define pm_qos_update_request(req, value)	cpu_latency_qos_update_request(req, value)
#define pm_qos_remove_request(req)		cpu_latency_qos_remove_request(req)
#define pm_qos_request_active(req)		cpu_latency_qos_request_active(req)
#define PM_QOS_REQ_AFFINE_CORES	0

#ifndef PCM_RUNTIME_CHECK
#define PCM_RUNTIME_CHECK(sub) snd_BUG_ON(!(sub) || !(sub)->runtime)
#endif

/* msm-4.x DMA attributes that have no equivalent: ignored */
#ifndef DMA_ATTR_FORCE_NON_COHERENT_COMPAT
#define DMA_ATTR_FORCE_NON_COHERENT_COMPAT
#ifndef DMA_ATTR_EXEC_MAPPING
#define DMA_ATTR_EXEC_MAPPING		0
#endif
#define DMA_ATTR_FORCE_NON_COHERENT	0
#define DMA_ATTR_DELAYED_UNMAP		0
#define DMA_ATTR_SKIP_ZEROING		0
#define DMA_ATTR_IOMMU_USE_UPSTREAM_HINT	0
#define DMA_ATTR_FORCE_COHERENT		0
#endif

/* msm-4.x subsystem API, see soc/subsys_compat.c */
void *subsystem_get(const char *name);
void *subsystem_get_with_fwname(const char *name, const char *fw_name);
void subsystem_put(void *subsys);
int subsystem_restart_dev(void *subsys);

/* msm-4.x ioremap/time names */
#define devm_ioremap_nocache(dev, off, size)	devm_ioremap(dev, off, size)
#define ioremap_nocache(off, size)		ioremap(off, size)
#define ktime_get_ts(ts)			ktime_get_ts64(ts)
#define ktime_get_real_ts(ts)			ktime_get_real_ts64(ts)
#define getrawmonotonic(ts)			ktime_get_raw_ts64(ts)
#define get_monotonic_boottime(ts)		ktime_get_boottime_ts64(ts)

#ifndef _AUDIO_COMPAT_TIMEVAL
#define _AUDIO_COMPAT_TIMEVAL
typedef s32 compat_time_t;
struct compat_timeval {
	compat_time_t	tv_sec;
	s32		tv_usec;
};
#endif

/* USB-C (typec) analog audio adapter detection is not available */
#define POWER_SUPPLY_TYPEC_NONE			0
#define POWER_SUPPLY_TYPEC_SINK_AUDIO_ADAPTER	5
#define POWER_SUPPLY_TYPEC_PR_SOURCE		2
#define POWER_SUPPLY_TYPEC_PR_DUAL		3
#define POWER_SUPPLY_PROP_TYPEC_MODE		0x7e01
#define POWER_SUPPLY_PROP_TYPEC_POWER_ROLE	0x7e02

#endif


