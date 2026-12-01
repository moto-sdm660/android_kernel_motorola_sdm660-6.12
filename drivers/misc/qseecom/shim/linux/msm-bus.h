/* SPDX-License-Identifier: GPL-2.0-only */
/* No msm_bus: the RPM keeps the crypto engine bus voted where TZ needs it */
#ifndef _SHIM_MSM_BUS_H
#define _SHIM_MSM_BUS_H
#include <linux/types.h>
struct platform_device;
struct msm_bus_scale_pdata { int dummy; };
static inline struct msm_bus_scale_pdata *msm_bus_cl_get_pdata(struct platform_device *pdev)
{ return NULL; }
static inline uint32_t msm_bus_scale_register_client(struct msm_bus_scale_pdata *pdata)
{ return 1; }
static inline int msm_bus_scale_client_update_request(uint32_t cl, unsigned int index)
{ return 0; }
static inline void msm_bus_scale_unregister_client(uint32_t cl) { }
#endif
