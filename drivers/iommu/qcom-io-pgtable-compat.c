// SPDX-License-Identifier: GPL-2.0-only
/*
 * Qualcomm's qcom-io-pgtable interface (msm kernels) on top of the mainline
 * io-pgtable code, for KGSL, which allocates per-process page tables itself
 * and has the GPU switch between them.
 */
#include <linux/io-pgtable.h>
#include <linux/iommu.h>
#include <linux/module.h>
#include <linux/qcom-io-pgtable.h>
#include <linux/scatterlist.h>

struct io_pgtable_ops *qcom_alloc_io_pgtable_ops(enum io_pgtable_fmt fmt,
						 struct qcom_io_pgtable_info *pgtbl_info,
						 void *cookie)
{
	/* Qualcomm's own LPAE variant is the standard stage 1 format here */
	if (fmt == QCOM_ARM_64_LPAE_S1)
		fmt = ARM_64_LPAE_S1;

	/* alloc_io_pgtable_ops() writes the TTBR back into pgtbl_info->cfg */
	return alloc_io_pgtable_ops(fmt, &pgtbl_info->cfg, cookie);
}
EXPORT_SYMBOL_GPL(qcom_alloc_io_pgtable_ops);

void qcom_free_io_pgtable_ops(struct io_pgtable_ops *ops)
{
	free_io_pgtable_ops(ops);
}
EXPORT_SYMBOL_GPL(qcom_free_io_pgtable_ops);

int qcom_arm_lpae_map_pages(struct io_pgtable_ops *ops, unsigned long iova,
			    phys_addr_t paddr, size_t pgsize, size_t pgcount,
			    int iommu_prot, gfp_t gfp, size_t *mapped)
{
	return ops->map_pages(ops, iova, paddr, pgsize, pgcount, iommu_prot, gfp,
			      mapped);
}
EXPORT_SYMBOL_GPL(qcom_arm_lpae_map_pages);

int qcom_arm_lpae_map(struct io_pgtable_ops *ops, unsigned long iova,
		      phys_addr_t paddr, size_t size, int iommu_prot, gfp_t gfp)
{
	size_t mapped = 0;

	return ops->map_pages(ops, iova, paddr, size, 1, iommu_prot, gfp, &mapped);
}
EXPORT_SYMBOL_GPL(qcom_arm_lpae_map);

/* Map a scatterlist with the biggest page sizes each chunk allows */
int qcom_arm_lpae_map_sg(struct io_pgtable_ops *ops, unsigned long iova,
			 struct scatterlist *sg, unsigned int nents, int prot,
			 gfp_t gfp, size_t *mapped)
{
	struct io_pgtable_cfg *cfg = &io_pgtable_ops_to_pgtable(ops)->cfg;
	struct scatterlist *s;
	unsigned int i;
	int ret = 0;

	*mapped = 0;
	for_each_sg(sg, s, nents, i) {
		phys_addr_t paddr = sg_phys(s);
		size_t len = s->length;

		while (len) {
			unsigned long addr_merge = iova | paddr;
			size_t pgsize, pgcount, done = 0;
			unsigned long pgsizes;

			/* biggest page that fits in len and both alignments */
			pgsizes = cfg->pgsize_bitmap & GENMASK(__fls(len), 0);
			if (addr_merge)
				pgsizes &= GENMASK(__ffs(addr_merge), 0);
			if (WARN_ON(!pgsizes)) {
				ret = -EINVAL;
				goto out;
			}
			pgsize = BIT(__fls(pgsizes));
			pgcount = len / pgsize;

			ret = ops->map_pages(ops, iova, paddr, pgsize, pgcount,
					     prot, gfp, &done);
			iova += done;
			paddr += done;
			len -= done;
			*mapped += done;
			if (ret)
				goto out;
			if (WARN_ON(!done)) {
				ret = -EINVAL;
				goto out;
			}
		}
	}
out:
	return ret;
}
EXPORT_SYMBOL_GPL(qcom_arm_lpae_map_sg);

size_t qcom_arm_lpae_unmap_pages(struct io_pgtable_ops *ops, unsigned long iova,
				 size_t pgsize, size_t pgcount,
				 struct iommu_iotlb_gather *gather)
{
	return ops->unmap_pages(ops, iova, pgsize, pgcount, gather);
}
EXPORT_SYMBOL_GPL(qcom_arm_lpae_unmap_pages);

size_t qcom_arm_lpae_unmap(struct io_pgtable_ops *ops, unsigned long iova,
			   size_t size, struct iommu_iotlb_gather *gather)
{
	return ops->unmap_pages(ops, iova, size, 1, gather);
}
EXPORT_SYMBOL_GPL(qcom_arm_lpae_unmap);

MODULE_LICENSE("GPL");
