/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * SDM630's TZ has no SHM bridge. Downstream still hands out TZ buffers from a
 * physically contiguous pool; plain kmalloc memory does the same job.
 */
#ifndef _SHIM_QTEE_SHMBRIDGE_H
#define _SHIM_QTEE_SHMBRIDGE_H
#include <linux/slab.h>
#include <linux/io.h>

#define VMID_HLOS	0x3
#define PERM_READ	0x4
#define PERM_WRITE	0x2
#define PERM_EXEC	0x1

struct qtee_shm {
	phys_addr_t paddr;
	void *vaddr;
	size_t size;
};

static inline bool qtee_shmbridge_is_enabled(void) { return false; }
static inline int32_t qtee_shmbridge_query(phys_addr_t paddr) { return 0; }
static inline int32_t qtee_shmbridge_register(phys_addr_t paddr, size_t size,
		uint32_t *ns_vmid_list, uint32_t *ns_vm_perm_list,
		uint32_t ns_vmid_num, uint32_t tz_perm, uint64_t *handle)
{ return 0; }
static inline int32_t qtee_shmbridge_deregister(uint64_t handle) { return 0; }

static inline int32_t qtee_shmbridge_allocate_shm(size_t size, struct qtee_shm *shm)
{
	shm->vaddr = kzalloc(size, GFP_KERNEL);
	if (!shm->vaddr)
		return -ENOMEM;
	shm->paddr = virt_to_phys(shm->vaddr);
	shm->size = size;
	return 0;
}

static inline void qtee_shmbridge_free_shm(struct qtee_shm *shm)
{
	kfree(shm->vaddr);
	shm->vaddr = NULL;
}
#endif
