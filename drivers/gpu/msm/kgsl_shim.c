// SPDX-License-Identifier: GPL-2.0-only
/*
 * msm-6.1 kernel functions KGSL calls that the Android common kernel lacks,
 * reduced to what an SDM630/SDM660 needs: no SHM bridge, no Gunyah VMs
 * (every buffer belongs to Linux), no secure GPU context.
 */
#include <linux/clk.h>
#include <linux/dma-buf.h>
#include <linux/io.h>
#include <linux/iommu.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/clk/qcom.h>
#include <linux/mem-buf.h>
#include <linux/qcom-iommu-util.h>
#include <linux/qtee_shmbridge.h>
#include <soc/qcom/secure_buffer.h>

/* TZ shared memory: plain physically contiguous memory, no bridge to register */
bool qtee_shmbridge_is_enabled(void)
{
	return false;
}

int32_t qtee_shmbridge_allocate_shm(size_t size, struct qtee_shm *shm)
{
	shm->vaddr = kzalloc(size, GFP_KERNEL);
	if (!shm->vaddr)
		return -ENOMEM;
	shm->paddr = virt_to_phys(shm->vaddr);
	shm->size = size;
	return 0;
}

void qtee_shmbridge_free_shm(struct qtee_shm *shm)
{
	kfree(shm->vaddr);
	shm->vaddr = NULL;
}

/* Stall-on-fault vs terminate is a debugging aid; keep the default */
int qcom_iommu_set_fault_model(struct iommu_domain *domain, int fault_model)
{
	return 0;
}

void qcom_clk_dump(struct clk *clk, struct regulator *regulator, bool calltrace)
{
}

/* No other VMs: Linux owns every buffer, read/write/exec */
bool mem_buf_dma_buf_exclusive_owner(struct dma_buf *dmabuf)
{
	return true;
}

int mem_buf_dma_buf_copy_vmperm(struct dma_buf *dmabuf, int **vmids, int **perms,
				int *nr_acl_entries)
{
	*vmids = kmalloc(sizeof(int), GFP_KERNEL);
	*perms = kmalloc(sizeof(int), GFP_KERNEL);
	if (!*vmids || !*perms) {
		kfree(*vmids);
		kfree(*perms);
		return -ENOMEM;
	}
	**vmids = VMID_HLOS;
	**perms = PERM_READ | PERM_WRITE | PERM_EXEC;
	*nr_acl_entries = 1;
	return 0;
}
