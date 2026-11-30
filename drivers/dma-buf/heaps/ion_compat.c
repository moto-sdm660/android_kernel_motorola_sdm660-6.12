// SPDX-License-Identifier: GPL-2.0
/*
 * /dev/ion on top of DMA-BUF heaps.
 *
 * Vendor blobs from the Android 9 / msm-4.4 era (QSEECom, the fingerprint
 * HAL, mm-camera, ACDB, libgsl and gralloc through libion...) still open
 * /dev/ion. Between them they use both ION ABIs:
 *
 *  - the legacy one: ALLOC returns a per-client handle that SHARE/MAP turn
 *    into a dma-buf fd, IMPORT turns an fd back into a handle and FREE drops
 *    it (msm-4.19 kept it behind CONFIG_ION_LEGACY);
 *  - the 4.12+ one: ALLOC returns a dma-buf fd directly, HEAP_QUERY lists the
 *    heaps (libion and BufferAllocator detect it by FREE(0) failing with
 *    -ENOTTY).
 *
 * Both are implemented here without the ION core: every buffer comes from a
 * DMA-BUF heap, so it is the same kind of dma-buf the rest of the system
 * allocates from /dev/dma_heap.
 *
 * The blobs ask for fixed msm heap ids, described by the downstream
 * "qcom,msm-ion" DT node:
 *
 *	qcom,ion {
 *		compatible = "qcom,msm-ion";
 *		qcom,ion-heap@25 { reg = <25>; qcom,ion-heap-type = "SYSTEM"; };
 *		qcom,ion-heap@27 { reg = <27>; memory-region = <&qseecom_mem>;
 *				   qcom,ion-heap-type = "DMA"; };
 *	};
 *
 * A "SYSTEM" heap allocates from the "system" heap, or "system-uncached"
 * without ION_FLAG_CACHED. A "DMA" heap gets its own CMA heap on the
 * reserved region (which must be a reusable shared-dma-pool), exported as
 * "qcom,<name>".
 */

#include <linux/cma.h>
#include <linux/compat.h>
#include <linux/dma-buf.h>
#include <linux/dma-direction.h>
#include <linux/dma-heap.h>
#include <linux/err.h>
#include <linux/fcntl.h>
#include <linux/fs.h>
#include <linux/idr.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/sort.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#define ION_IOC_MAGIC		'I'
#define ION_NUM_HEAP_IDS	32
#define ION_HEAP_NAME_LEN	32
#define ION_ABI_VERSION		2

#define ION_HEAP_TYPE_SYSTEM	0
#define ION_HEAP_TYPE_DMA	2

#define ION_FLAG_CACHED		BIT(0)
#define ION_FLAG_SECURE		BIT(31)

/* 4.12+ ABI */
struct ion_allocation_data {
	__u64 len;
	__u32 heap_id_mask;
	__u32 flags;
	__u32 fd;
	__u32 unused;
};

struct ion_heap_data {
	char name[ION_HEAP_NAME_LEN];
	__u32 type;
	__u32 heap_id;
	__u32 reserved0;
	__u32 reserved1;
	__u32 reserved2;
};

struct ion_heap_query {
	__u32 cnt;
	__u32 reserved0;
	__u64 heaps;
	__u32 reserved1;
	__u32 reserved2;
};

/* Legacy ABI */
struct ion_old_allocation_data {
	size_t len;
	size_t align;
	unsigned int heap_id_mask;
	unsigned int flags;
	int handle;
};

#ifdef CONFIG_COMPAT
struct compat_ion_old_allocation_data {
	compat_size_t len;
	compat_size_t align;
	compat_uint_t heap_id_mask;
	compat_uint_t flags;
	compat_int_t handle;
};
#endif

struct ion_fd_data {
	int handle;
	int fd;
};

/* ION_IOC_CUSTOM: msm cache maintenance on a buffer (first two fields of
 * struct ion_flush_data are the handle and the fd, in both ABIs) */
struct ion_custom_data {
	__u32 cmd;
	__u32 pad;
	__u64 arg;
};

#ifdef CONFIG_COMPAT
struct compat_ion_custom_data {
	compat_uint_t cmd;
	compat_uint_t arg;
};
#endif

struct ion_flush_head {
	int handle;
	int fd;
};

#define ION_IOC_MSM_MAGIC	'M'
#define ION_IOC_CLEAN_CACHES_NR		0
#define ION_IOC_INV_CACHES_NR		1
#define ION_IOC_CLEAN_INV_CACHES_NR	2

struct ion_handle_data {
	int handle;
};

#define ION_IOC_ALLOC		_IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data)
#define ION_IOC_OLD_ALLOC	_IOWR(ION_IOC_MAGIC, 0, struct ion_old_allocation_data)
#ifdef CONFIG_COMPAT
#define ION_IOC_OLD_ALLOC32	_IOWR(ION_IOC_MAGIC, 0, struct compat_ion_old_allocation_data)
#endif
#define ION_IOC_FREE		_IOWR(ION_IOC_MAGIC, 1, struct ion_handle_data)
#define ION_IOC_CUSTOM		_IOWR(ION_IOC_MAGIC, 6, struct ion_custom_data)
#ifdef CONFIG_COMPAT
#define ION_IOC_CUSTOM32	_IOWR(ION_IOC_MAGIC, 6, struct compat_ion_custom_data)
#endif
#define ION_IOC_MAP		_IOWR(ION_IOC_MAGIC, 2, struct ion_fd_data)
#define ION_IOC_SHARE		_IOWR(ION_IOC_MAGIC, 4, struct ion_fd_data)
#define ION_IOC_IMPORT		_IOWR(ION_IOC_MAGIC, 5, struct ion_fd_data)
#define ION_IOC_SYNC		_IOWR(ION_IOC_MAGIC, 7, struct ion_fd_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)
#define ION_IOC_ABI_VERSION	_IOR(ION_IOC_MAGIC, 9, __u32)

struct ion_compat_heap {
	u32 id;
	u32 type;
	char name[ION_HEAP_NAME_LEN];
	struct dma_heap *cached;
	struct dma_heap *uncached;	/* NULL: always cached */
};

/* Sorted by descending id: ION tried the highest id of a mask first */
static struct ion_compat_heap ion_heaps[ION_NUM_HEAP_IDS];
static int ion_nr_heaps;

struct ion_compat_client {
	struct mutex lock;
	struct idr handles;
};

struct ion_compat_handle {
	struct dma_buf *dmabuf;
	unsigned int refs;
};

/* Names the msm-4.19 DT gave these heaps */
static const char *ion_msm_heap_name(u32 id)
{
	switch (id) {
	case 19: return "qsecom_ta";
	case 20: return "camera_preview";
	case 22: return "adsp";
	case 25: return "system";
	case 26: return "user_contig";
	case 27: return "qsecom";
	case 28: return "audio";
	default: return NULL;
	}
}

static struct dma_buf *ion_compat_alloc(size_t len, u32 heap_id_mask, u32 flags)
{
	struct dma_buf *dmabuf = ERR_PTR(-ENODEV);
	int i;

	if (!len)
		return ERR_PTR(-EINVAL);

	if (flags & ION_FLAG_SECURE) {
		pr_warn_ratelimited("ion: secure buffers are not supported (mask 0x%x flags 0x%x)\n",
				    heap_id_mask, flags);
		return ERR_PTR(-EINVAL);
	}

	for (i = 0; i < ion_nr_heaps; i++) {
		struct ion_compat_heap *h = &ion_heaps[i];
		struct dma_heap *heap;

		if (!(heap_id_mask & BIT(h->id)))
			continue;

		heap = (flags & ION_FLAG_CACHED) || !h->uncached ?
			h->cached : h->uncached;
		dmabuf = dma_heap_buffer_alloc(heap, len, O_RDWR | O_CLOEXEC, 0);
		if (!IS_ERR(dmabuf))
			break;
	}

	return dmabuf;
}

/*
 * The msm-4.19 in-kernel ION allocation API, for drivers ported from it
 * (the audio techpack's msm_audio_ion): a dma-buf from the heaps the msm
 * heap ids map to.
 */
struct dma_buf *ion_alloc(size_t len, unsigned int heap_id_mask,
			  unsigned int flags)
{
	return ion_compat_alloc(len, heap_id_mask, flags);
}
EXPORT_SYMBOL_GPL(ion_alloc);

static int ion_compat_alloc_fd(size_t len, u32 heap_id_mask, u32 flags)
{
	struct dma_buf *dmabuf;
	int fd;

	dmabuf = ion_compat_alloc(len, heap_id_mask, flags);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	fd = dma_buf_fd(dmabuf, O_CLOEXEC);
	if (fd < 0)
		dma_buf_put(dmabuf);

	return fd;
}

/* Takes over the caller's dmabuf reference */
static int ion_compat_handle_create(struct ion_compat_client *client,
				    struct dma_buf *dmabuf)
{
	struct ion_compat_handle *handle;
	int id;

	handle = kzalloc(sizeof(*handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;

	handle->dmabuf = dmabuf;
	handle->refs = 1;

	mutex_lock(&client->lock);
	/* Handle 0 stays invalid: libion probes the ABI with FREE(0) */
	id = idr_alloc(&client->handles, handle, 1, 0, GFP_KERNEL);
	mutex_unlock(&client->lock);

	if (id < 0)
		kfree(handle);

	return id;
}

static int ion_compat_old_alloc(struct ion_compat_client *client, size_t len,
				u32 heap_id_mask, u32 flags)
{
	struct dma_buf *dmabuf;
	int id;

	dmabuf = ion_compat_alloc(len, heap_id_mask, flags);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	id = ion_compat_handle_create(client, dmabuf);
	if (id < 0)
		dma_buf_put(dmabuf);

	return id;
}

static int ion_compat_free(struct ion_compat_client *client, int id)
{
	struct ion_compat_handle *handle;
	struct dma_buf *dmabuf = NULL;

	/*
	 * libion and BufferAllocator call FREE(0) to tell the ABIs apart and
	 * expect -ENOTTY from a 4.12+ kernel. Answer that way so they use the
	 * fd based ALLOC, as with CONFIG_ION_LEGACY on msm-4.19.
	 */
	if (!id)
		return -ENOTTY;

	mutex_lock(&client->lock);
	handle = idr_find(&client->handles, id);
	if (!handle) {
		mutex_unlock(&client->lock);
		return -EINVAL;
	}
	if (!--handle->refs) {
		idr_remove(&client->handles, id);
		dmabuf = handle->dmabuf;
		kfree(handle);
	}
	mutex_unlock(&client->lock);

	if (dmabuf)
		dma_buf_put(dmabuf);

	return 0;
}

static int ion_compat_share(struct ion_compat_client *client, int id)
{
	struct ion_compat_handle *handle;
	struct dma_buf *dmabuf;
	int fd;

	mutex_lock(&client->lock);
	handle = idr_find(&client->handles, id);
	if (!handle) {
		mutex_unlock(&client->lock);
		return -EINVAL;
	}
	dmabuf = handle->dmabuf;
	get_dma_buf(dmabuf);
	mutex_unlock(&client->lock);

	fd = dma_buf_fd(dmabuf, O_CLOEXEC);
	if (fd < 0)
		dma_buf_put(dmabuf);

	return fd;
}

static int ion_compat_import(struct ion_compat_client *client, int fd)
{
	struct ion_compat_handle *handle;
	struct dma_buf *dmabuf;
	int id;

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	/* Like ION: importing a buffer the client has returns its handle */
	mutex_lock(&client->lock);
	idr_for_each_entry(&client->handles, handle, id) {
		if (handle->dmabuf == dmabuf) {
			handle->refs++;
			mutex_unlock(&client->lock);
			dma_buf_put(dmabuf);
			return id;
		}
	}
	mutex_unlock(&client->lock);

	id = ion_compat_handle_create(client, dmabuf);
	if (id < 0)
		dma_buf_put(dmabuf);

	return id;
}

static int ion_compat_sync(int fd)
{
	struct dma_buf *dmabuf;

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	/* Write back and invalidate the CPU caches for the device */
	dma_buf_begin_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
	dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
	dma_buf_put(dmabuf);

	return 0;
}

/* The msm cache ops ION_IOC_{CLEAN,INV,CLEAN_INV}_CACHES: sync the whole buffer */
static int ion_compat_custom(struct ion_compat_client *client, u32 cmd,
			     void __user *arg)
{
	struct ion_flush_head flush;
	struct ion_compat_handle *handle;
	struct dma_buf *dmabuf;
	int ret = 0;

	/*
	 * ION_IOC_PREFETCH / ION_IOC_DRAIN (nr 3, 4) hint the secure heaps to
	 * pre-allocate or release their memory (the media blobs send them);
	 * there are no secure heaps here, so there is nothing to do.
	 */
	if (_IOC_TYPE(cmd) == ION_IOC_MSM_MAGIC &&
	    (_IOC_NR(cmd) == 3 || _IOC_NR(cmd) == 4))
		return 0;

	if (_IOC_TYPE(cmd) != ION_IOC_MSM_MAGIC ||
	    _IOC_NR(cmd) > ION_IOC_CLEAN_INV_CACHES_NR) {
		pr_warn_ratelimited("ion: %s: unsupported custom cmd 0x%x\n",
				    current->comm, cmd);
		return -ENOTTY;
	}

	if (copy_from_user(&flush, arg, sizeof(flush)))
		return -EFAULT;

	if (flush.handle > 0) {
		mutex_lock(&client->lock);
		handle = idr_find(&client->handles, flush.handle);
		dmabuf = handle ? handle->dmabuf : NULL;
		if (dmabuf)
			get_dma_buf(dmabuf);
		mutex_unlock(&client->lock);
		if (!dmabuf)
			return -EINVAL;
	} else if (flush.fd >= 0) {
		dmabuf = dma_buf_get(flush.fd);
		if (IS_ERR(dmabuf))
			return PTR_ERR(dmabuf);
	} else {
		return -EINVAL;
	}

	switch (_IOC_NR(cmd)) {
	case ION_IOC_CLEAN_CACHES_NR:
		ret = dma_buf_end_cpu_access(dmabuf, DMA_TO_DEVICE);
		break;
	case ION_IOC_INV_CACHES_NR:
		ret = dma_buf_begin_cpu_access(dmabuf, DMA_FROM_DEVICE);
		break;
	default:
		ret = dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
		if (!ret)
			ret = dma_buf_begin_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
		break;
	}
	dma_buf_put(dmabuf);

	return ret;
}

static int ion_compat_query(struct ion_heap_query *query)
{
	struct ion_heap_data __user *buffer = u64_to_user_ptr(query->heaps);
	int i, cnt;

	if (query->reserved0 || query->reserved1 || query->reserved2)
		return -EINVAL;

	if (!buffer) {
		query->cnt = ion_nr_heaps;
		return 0;
	}

	cnt = min_t(u32, query->cnt, ion_nr_heaps);
	for (i = 0; i < cnt; i++) {
		struct ion_heap_data hdata = {
			.type = ion_heaps[i].type,
			.heap_id = ion_heaps[i].id,
		};

		strscpy(hdata.name, ion_heaps[i].name, sizeof(hdata.name));
		if (copy_to_user(&buffer[i], &hdata, sizeof(hdata)))
			return -EFAULT;
	}
	query->cnt = cnt;

	return 0;
}

static long ion_compat_ioctl(struct file *filp, unsigned int cmd,
			     unsigned long arg)
{
	struct ion_compat_client *client = filp->private_data;
	void __user *uarg = (void __user *)arg;
	int ret;

	switch (cmd) {
	case ION_IOC_ALLOC: {
		struct ion_allocation_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_compat_alloc_fd(data.len, data.heap_id_mask, data.flags);
		if (ret < 0)
			return ret;
		data.fd = ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_OLD_ALLOC: {
		struct ion_old_allocation_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_compat_old_alloc(client, data.len, data.heap_id_mask,
					   data.flags);
		if (ret < 0)
			return ret;
		data.handle = ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
#ifdef CONFIG_COMPAT
	case ION_IOC_OLD_ALLOC32: {
		struct compat_ion_old_allocation_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_compat_old_alloc(client, data.len, data.heap_id_mask,
					   data.flags);
		if (ret < 0)
			return ret;
		data.handle = ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
#endif
	case ION_IOC_CUSTOM: {
		struct ion_custom_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_compat_custom(client, data.cmd,
					 u64_to_user_ptr(data.arg));
	}
#ifdef CONFIG_COMPAT
	case ION_IOC_CUSTOM32: {
		struct compat_ion_custom_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_compat_custom(client, data.cmd, compat_ptr(data.arg));
	}
#endif
	case ION_IOC_FREE: {
		struct ion_handle_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_compat_free(client, data.handle);
	}
	case ION_IOC_SHARE:
	case ION_IOC_MAP: {
		struct ion_fd_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_compat_share(client, data.handle);
		if (ret < 0)
			return ret;
		data.fd = ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_IMPORT: {
		struct ion_fd_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_compat_import(client, data.fd);
		if (ret < 0)
			return ret;
		data.handle = ret;
		if (copy_to_user(uarg, &data, sizeof(data)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_SYNC: {
		struct ion_fd_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_compat_sync(data.fd);
	}
	case ION_IOC_HEAP_QUERY: {
		struct ion_heap_query query;

		if (copy_from_user(&query, uarg, sizeof(query)))
			return -EFAULT;
		ret = ion_compat_query(&query);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &query, sizeof(query)))
			return -EFAULT;
		return 0;
	}
	case ION_IOC_ABI_VERSION: {
		u32 version = ION_ABI_VERSION;

		if (copy_to_user(uarg, &version, sizeof(version)))
			return -EFAULT;
		return 0;
	}
	default:
		/*
		 * msm ION_IOC_CUSTOM cache ops etc.: msm-4.19 had none either.
		 * DEBUG: log what the blobs ask for, to see if any of them
		 * (gralloc, libgsl) calls the msm cache maintenance ioctls.
		 */
		pr_warn_ratelimited("ion: %s: unsupported ioctl 0x%x\n",
				    current->comm, cmd);
		return -ENOTTY;
	}
}

static int ion_compat_open(struct inode *inode, struct file *filp)
{
	struct ion_compat_client *client;

	client = kzalloc(sizeof(*client), GFP_KERNEL);
	if (!client)
		return -ENOMEM;

	mutex_init(&client->lock);
	idr_init_base(&client->handles, 1);
	filp->private_data = client;

	return 0;
}

static int ion_compat_release(struct inode *inode, struct file *filp)
{
	struct ion_compat_client *client = filp->private_data;
	struct ion_compat_handle *handle;
	int id;

	idr_for_each_entry(&client->handles, handle, id) {
		dma_buf_put(handle->dmabuf);
		kfree(handle);
	}
	idr_destroy(&client->handles);
	kfree(client);

	return 0;
}

static const struct file_operations ion_compat_fops = {
	.owner		= THIS_MODULE,
	.open		= ion_compat_open,
	.release	= ion_compat_release,
	.unlocked_ioctl	= ion_compat_ioctl,
	.compat_ioctl	= compat_ptr_ioctl,
};

static struct miscdevice ion_compat_miscdev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ion",
	.fops	= &ion_compat_fops,
};

struct ion_compat_cma_match {
	const char *region;
	struct cma *cma;
};

static int ion_compat_cma_match(struct cma *cma, void *data)
{
	struct ion_compat_cma_match *match = data;

	if (strcmp(cma_get_name(cma), match->region))
		return 0;

	match->cma = cma;
	return 1;
}

static int ion_compat_add_cma_heap(struct ion_compat_heap *h,
				   struct device_node *child)
{
	struct ion_compat_cma_match match = { };
	struct device_node *region;
	char heap_name[ION_HEAP_NAME_LEN + 8];
	struct dma_heap *heap;

	region = of_parse_phandle(child, "memory-region", 0);
	if (!region)
		return -EINVAL;
	match.region = kbasename(region->full_name);
	cma_for_each_area(ion_compat_cma_match, &match);
	of_node_put(region);
	if (!match.cma) {
		pr_err("ion: heap %u: %s is not a CMA area (reusable shared-dma-pool)\n",
		       h->id, match.region);
		return -ENODEV;
	}

	snprintf(heap_name, sizeof(heap_name), "qcom,%s", h->name);
	heap = cma_heap_add(match.cma, kstrdup_const(heap_name, GFP_KERNEL));
	if (IS_ERR(heap))
		return PTR_ERR(heap);

	h->type = ION_HEAP_TYPE_DMA;
	h->cached = heap;
	return 0;
}

static int ion_compat_add_system_heap(struct ion_compat_heap *h)
{
	h->cached = dma_heap_find("system");
	h->uncached = dma_heap_find("system-uncached");
	if (!h->cached)
		return -EPROBE_DEFER;
	/* The name BufferAllocator looks for on a 4.12+ ION */
	strscpy(h->name, "ion_system_heap", sizeof(h->name));
	h->type = ION_HEAP_TYPE_SYSTEM;
	return 0;
}

static int ion_compat_heap_cmp(const void *a, const void *b)
{
	const struct ion_compat_heap *ha = a, *hb = b;

	return hb->id - ha->id;
}

static int __init ion_compat_init(void)
{
	struct device_node *np, *child;
	int ret;

	np = of_find_compatible_node(NULL, NULL, "qcom,msm-ion");
	if (!np)
		return 0;

	for_each_available_child_of_node(np, child) {
		struct ion_compat_heap *h = &ion_heaps[ion_nr_heaps];
		const char *type, *name;
		u32 id;

		if (ion_nr_heaps == ION_NUM_HEAP_IDS) {
			of_node_put(child);
			break;
		}

		if (of_property_read_u32(child, "reg", &id) ||
		    id >= ION_NUM_HEAP_IDS ||
		    of_property_read_string(child, "qcom,ion-heap-type", &type)) {
			pr_err("ion: bad heap node %pOF\n", child);
			continue;
		}

		h->id = id;
		name = ion_msm_heap_name(id);
		if (name)
			strscpy(h->name, name, sizeof(h->name));
		else
			snprintf(h->name, sizeof(h->name), "heap%u", id);

		if (!strcmp(type, "SYSTEM"))
			ret = ion_compat_add_system_heap(h);
		else if (!strcmp(type, "DMA"))
			ret = ion_compat_add_cma_heap(h, child);
		else
			ret = -EINVAL;

		if (ret) {
			pr_err("ion: heap %u (%s): %d\n", id, type, ret);
			memset(h, 0, sizeof(*h));
			continue;
		}

		pr_info("ion: heap %u (%s) -> %s\n", id, h->name,
			dma_heap_get_name(h->cached));
		ion_nr_heaps++;
	}
	of_node_put(np);

	sort(ion_heaps, ion_nr_heaps, sizeof(ion_heaps[0]),
	     ion_compat_heap_cmp, NULL);

	return misc_register(&ion_compat_miscdev);
}
/* After the system heap and the CMA areas */
late_initcall(ion_compat_init);

MODULE_DESCRIPTION("ION ioctl interface on top of DMA-BUF heaps");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS(DMA_BUF);
