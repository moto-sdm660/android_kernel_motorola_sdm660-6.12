// SPDX-License-Identifier: GPL-2.0-only
/*
 * msm-4.x subsystem interface on top of remoteproc.
 *
 * Qualcomm vendor binaries of the msm-4.x era find the DSPs on the
 * "msm_subsys" bus (/sys/bus/msm_subsys/devices/subsysN/{name,state}, read
 * by libmdmdetect) and keep one running by holding /dev/subsys_<name> open
 * (the peripheral manager, pm-service, does that for the modem). Opening
 * the node boots the remote processor, closing the last reference shuts it
 * down again.
 *
 * Provide that interface for remoteprocs listed in a DT node:
 *
 *	msm-subsys {
 *		compatible = "qcom,msm-subsys-compat";
 *		remoteprocs = <&remoteproc_mss>, <&adsp_pil>;
 *		remoteproc-names = "modem", "adsp";
 *	};
 */

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/remoteproc.h>
#include <linux/remoteproc/qcom_rproc.h>
#include <soc/qcom/subsystem_restart.h>
#include <linux/slab.h>

#define MSM_SUBSYS_MAX	8

struct msm_subsys {
	struct device dev;
	struct cdev cdev;
	struct rproc *rproc;
	const char *name;
	struct mutex lock;
	unsigned int open_count;
	unsigned int crash_count;
	char restart_level[16];
};

static struct bus_type msm_subsys_bus_type = {
	.name = "msm_subsys",
};

static struct class *msm_subsys_class;
static dev_t msm_subsys_devt;

#define to_msm_subsys(d) container_of(d, struct msm_subsys, dev)

static ssize_t name_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	return sysfs_emit(buf, "%s\n", to_msm_subsys(dev)->name);
}
static DEVICE_ATTR_RO(name);

static ssize_t state_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	struct rproc *rproc = to_msm_subsys(dev)->rproc;
	const char *state;

	switch (rproc->state) {
	case RPROC_RUNNING:
	case RPROC_ATTACHED:
		state = "ONLINE";
		break;
	case RPROC_CRASHED:
		state = "CRASHED";
		break;
	default:
		state = "OFFLINE";
		break;
	}

	return sysfs_emit(buf, "%s\n", state);
}
static DEVICE_ATTR_RO(state);

static ssize_t crash_count_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%u\n", to_msm_subsys(dev)->crash_count);
}
static DEVICE_ATTR_RO(crash_count);

/* Kept for init.qcom.rc writes; remoteproc recovery is always on */
static ssize_t restart_level_show(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n", to_msm_subsys(dev)->restart_level);
}

static ssize_t restart_level_store(struct device *dev,
				   struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct msm_subsys *subsys = to_msm_subsys(dev);

	strscpy(subsys->restart_level, buf, sizeof(subsys->restart_level));
	strim(subsys->restart_level);
	return count;
}
static DEVICE_ATTR_RW(restart_level);

static ssize_t firmware_name_show(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n", to_msm_subsys(dev)->rproc->firmware);
}
static DEVICE_ATTR_RO(firmware_name);

static struct attribute *msm_subsys_attrs[] = {
	&dev_attr_name.attr,
	&dev_attr_state.attr,
	&dev_attr_crash_count.attr,
	&dev_attr_restart_level.attr,
	&dev_attr_firmware_name.attr,
	NULL,
};
ATTRIBUTE_GROUPS(msm_subsys);

static int msm_subsys_open(struct inode *inode, struct file *filp)
{
	struct msm_subsys *subsys = container_of(inode->i_cdev,
						 struct msm_subsys, cdev);
	int ret = 0;

	mutex_lock(&subsys->lock);
	if (!subsys->open_count) {
		ret = rproc_boot(subsys->rproc);
		if (ret)
			dev_err(&subsys->dev, "boot failed: %d\n", ret);
	}
	if (!ret)
		subsys->open_count++;
	mutex_unlock(&subsys->lock);

	if (!ret)
		filp->private_data = subsys;
	return ret;
}

static int msm_subsys_release(struct inode *inode, struct file *filp)
{
	struct msm_subsys *subsys = filp->private_data;

	mutex_lock(&subsys->lock);
	if (!--subsys->open_count)
		rproc_shutdown(subsys->rproc);
	mutex_unlock(&subsys->lock);

	return 0;
}

static const struct file_operations msm_subsys_fops = {
	.owner = THIS_MODULE,
	.open = msm_subsys_open,
	.release = msm_subsys_release,
};

static void msm_subsys_dev_release(struct device *dev)
{
	struct msm_subsys *subsys = to_msm_subsys(dev);

	rproc_put(subsys->rproc);
	kfree(subsys);
}

static int msm_subsys_add(struct device *parent, struct rproc *rproc,
			  const char *name, int index)
{
	struct msm_subsys *subsys;
	int ret;

	subsys = kzalloc(sizeof(*subsys), GFP_KERNEL);
	if (!subsys) {
		rproc_put(rproc);
		return -ENOMEM;
	}

	subsys->rproc = rproc;
	subsys->name = name;
	mutex_init(&subsys->lock);
	strscpy(subsys->restart_level, "RELATED", sizeof(subsys->restart_level));

	device_initialize(&subsys->dev);
	subsys->dev.parent = parent;
	subsys->dev.bus = &msm_subsys_bus_type;
	subsys->dev.groups = msm_subsys_groups;
	subsys->dev.release = msm_subsys_dev_release;
	dev_set_name(&subsys->dev, "subsys%d", index);

	ret = device_add(&subsys->dev);
	if (ret)
		goto put;

	cdev_init(&subsys->cdev, &msm_subsys_fops);
	subsys->cdev.owner = THIS_MODULE;
	ret = cdev_add(&subsys->cdev, MKDEV(MAJOR(msm_subsys_devt), index), 1);
	if (ret)
		goto del;

	if (IS_ERR(device_create(msm_subsys_class, &subsys->dev,
				 MKDEV(MAJOR(msm_subsys_devt), index), NULL,
				 "subsys_%s", name))) {
		ret = -ENOMEM;
		goto cdev;
	}

	dev_info(parent, "subsys%d: %s -> %s\n", index, name, rproc->name);
	return 0;

cdev:
	cdev_del(&subsys->cdev);
del:
	device_del(&subsys->dev);
put:
	put_device(&subsys->dev);
	return ret;
}

/*
 * subsys_notif_register_notifier(): the msm-4.x SSR notifications, on top of
 * the remoteproc SSR notifier of the same subsystem. The downstream names
 * differ from the mainline SSR names.
 */
struct msm_subsys_notif {
	struct notifier_block nb;	/* registered with remoteproc */
	struct notifier_block *client;
	struct notif_data data;
	void *handle;			/* qcom_register_ssr_notifier() */
};

static const struct {
	const char *msm;
	const char *ssr;
} msm_subsys_ssr_names[] = {
	{ "modem", "mpss" },
	{ "adsp", "lpass" },
	{ "cdsp", "cdsp" },
	{ "slpi", "dsps" },
};

static int msm_subsys_notif_cb(struct notifier_block *nb, unsigned long code,
			       void *data)
{
	struct msm_subsys_notif *n = container_of(nb, struct msm_subsys_notif,
						  nb);
	struct qcom_ssr_notify_data *ssr = data;
	unsigned long msm_code;

	switch (code) {
	case QCOM_SSR_BEFORE_POWERUP:
		msm_code = SUBSYS_BEFORE_POWERUP;
		break;
	case QCOM_SSR_AFTER_POWERUP:
		msm_code = SUBSYS_AFTER_POWERUP;
		break;
	case QCOM_SSR_BEFORE_SHUTDOWN:
		msm_code = SUBSYS_BEFORE_SHUTDOWN;
		break;
	case QCOM_SSR_AFTER_SHUTDOWN:
		msm_code = SUBSYS_AFTER_SHUTDOWN;
		break;
	default:
		return NOTIFY_DONE;
	}

	n->data.crashed = ssr && ssr->crashed ? CRASH_STATUS_ERR_FATAL :
						CRASH_STATUS_NO_CRASH;
	return n->client->notifier_call(n->client, msm_code, &n->data);
}

void *subsys_notif_register_notifier(const char *subsys_name,
				     struct notifier_block *nb)
{
	const char *ssr_name = subsys_name;
	struct msm_subsys_notif *n;
	int i;

	for (i = 0; i < ARRAY_SIZE(msm_subsys_ssr_names); i++) {
		if (!strcmp(subsys_name, msm_subsys_ssr_names[i].msm)) {
			ssr_name = msm_subsys_ssr_names[i].ssr;
			break;
		}
	}

	n = kzalloc(sizeof(*n), GFP_KERNEL);
	if (!n)
		return ERR_PTR(-ENOMEM);

	n->client = nb;
	n->nb.notifier_call = msm_subsys_notif_cb;
	n->handle = qcom_register_ssr_notifier(ssr_name, &n->nb);
	if (IS_ERR(n->handle)) {
		void *err = n->handle;

		kfree(n);
		return err;
	}

	return n;
}
EXPORT_SYMBOL_GPL(subsys_notif_register_notifier);

int subsys_notif_unregister_notifier(void *subsys_handle,
				     struct notifier_block *nb)
{
	struct msm_subsys_notif *n = subsys_handle;
	int ret;

	if (IS_ERR_OR_NULL(n))
		return -EINVAL;

	ret = qcom_unregister_ssr_notifier(n->handle, &n->nb);
	kfree(n);
	return ret;
}
EXPORT_SYMBOL_GPL(subsys_notif_unregister_notifier);

static int msm_subsys_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	int i, count, ret;

	count = of_count_phandle_with_args(np, "remoteprocs", NULL);
	if (count <= 0 || count > MSM_SUBSYS_MAX)
		return -EINVAL;

	for (i = 0; i < count; i++) {
		struct device_node *rnp;
		const char *name;
		struct rproc *rproc;
		phandle ph;

		if (of_property_read_string_index(np, "remoteproc-names", i,
						  &name))
			return -EINVAL;

		rnp = of_parse_phandle(np, "remoteprocs", i);
		if (!rnp)
			return -EINVAL;
		ph = rnp->phandle;
		of_node_put(rnp);

		/* Defers until the remoteproc driver has probed */
		rproc = rproc_get_by_phandle(ph);
		if (!rproc)
			return -EPROBE_DEFER;

		ret = msm_subsys_add(&pdev->dev, rproc, name, i);
		if (ret)
			return ret;
	}

	return 0;
}

static const struct of_device_id msm_subsys_of_match[] = {
	{ .compatible = "qcom,msm-subsys-compat" },
	{}
};
MODULE_DEVICE_TABLE(of, msm_subsys_of_match);

static struct platform_driver msm_subsys_driver = {
	.probe = msm_subsys_probe,
	.driver = {
		.name = "msm-subsys-compat",
		.of_match_table = msm_subsys_of_match,
		/* subsys devices can't be torn down cleanly once handed out */
		.suppress_bind_attrs = true,
	},
};

static int __init msm_subsys_init(void)
{
	int ret;

	ret = bus_register(&msm_subsys_bus_type);
	if (ret)
		return ret;

	ret = alloc_chrdev_region(&msm_subsys_devt, 0, MSM_SUBSYS_MAX,
				  "subsys");
	if (ret)
		goto bus;

	msm_subsys_class = class_create("subsys");
	if (IS_ERR(msm_subsys_class)) {
		ret = PTR_ERR(msm_subsys_class);
		goto chrdev;
	}

	ret = platform_driver_register(&msm_subsys_driver);
	if (ret)
		goto class;

	return 0;

class:
	class_destroy(msm_subsys_class);
chrdev:
	unregister_chrdev_region(msm_subsys_devt, MSM_SUBSYS_MAX);
bus:
	bus_unregister(&msm_subsys_bus_type);
	return ret;
}
module_init(msm_subsys_init);

MODULE_DESCRIPTION("msm-4.x subsystem interface on top of remoteproc");
MODULE_LICENSE("GPL");
