/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * The part of the msm-4.x secure buffer API the ported drivers (fastrpc) use,
 * on top of qcom_scm_assign_mem().
 */
#ifndef __QCOM_SECURE_BUFFER_H__
#define __QCOM_SECURE_BUFFER_H__

#include <linux/scatterlist.h>
#include <linux/firmware/qcom/qcom_scm.h>

enum vmid {
	VMID_HLOS = 0x3,
	VMID_CP_TOUCH = 0x8,
	VMID_CP_BITSTREAM = 0x9,
	VMID_CP_PIXEL = 0xA,
	VMID_CP_NON_PIXEL = 0xB,
	VMID_CP_CAMERA = 0xD,
	VMID_HLOS_FREE = 0xE,
	VMID_MSS_MSA = 0xF,
	VMID_MSS_NONMSA = 0x10,
	VMID_CP_SEC_DISPLAY = 0x11,
	VMID_CP_APP = 0x12,
	VMID_WLAN = 0x18,
	VMID_WLAN_CE = 0x19,
	VMID_CP_SPSS_SP = 0x1A,
	VMID_CP_CAMERA_PREVIEW = 0x1D,
	VMID_CP_SPSS_SP_SHARED = 0x22,
	VMID_CP_SPSS_HLOS_SHARED = 0x24,
	VMID_CP_CDSP = 0x2A,
	VMID_NAV = 0x2B,
	VMID_LAST,
	VMID_INVAL = -1
};

#define PERM_READ	0x4
#define PERM_WRITE	0x2
#define PERM_EXEC	0x1

static inline int hyp_assign_phys(phys_addr_t addr, u64 size,
				  u32 *source_vmlist, int source_nelems,
				  int *dest_vmids, int *dest_perms,
				  int dest_nelems)
{
	struct qcom_scm_vmperm *newvm;
	u64 src = 0;
	int i, ret;

	newvm = kcalloc(dest_nelems, sizeof(*newvm), GFP_KERNEL);
	if (!newvm)
		return -ENOMEM;
	for (i = 0; i < source_nelems; i++)
		src |= BIT_ULL(source_vmlist[i]);
	for (i = 0; i < dest_nelems; i++) {
		newvm[i].vmid = dest_vmids[i];
		newvm[i].perm = dest_perms[i];
	}
	ret = qcom_scm_assign_mem(addr, size, &src, newvm, dest_nelems);
	kfree(newvm);
	return ret;
}

static inline int msm_secure_table(struct sg_table *table) { return -EINVAL; }
static inline int msm_unsecure_table(struct sg_table *table) { return -EINVAL; }
static inline bool msm_secure_v2_is_supported(void) { return false; }

#endif
