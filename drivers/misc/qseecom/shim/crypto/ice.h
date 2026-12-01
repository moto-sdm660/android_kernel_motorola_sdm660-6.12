/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _SHIM_ICE_H
#define _SHIM_ICE_H
static inline int qcom_ice_setup_ice_hw(const char *storage_type, int enable) { return 0; }
static inline void qcom_ice_set_fde_flag(int flag) { }
#endif
