// SPDX-License-Identifier: GPL-2.0-only
/*
 * Stand in for the msm-4.x diag driver's QRTR servers, and drop the data.
 *
 * On SDM660 the modem and ADSP send their diag traffic over QRTR: the
 * application processor runs the servers (service 0x1001, instance
 * <peripheral base> + {CNTL 0, DATA 2, DCI 4}) and the remote diag tasks
 * send to them as clients. With no server, the modem's diag task can't
 * hand its buffers off, starves, and the modem's watchdog takes it down
 * about 20 s after it comes online ("dog_hb.c:266:Task starvation: diag").
 *
 * Until there is a real /dev/diag, publish those servers and discard
 * whatever arrives.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/net.h>
#include <linux/qrtr.h>
#include <linux/slab.h>
#include <linux/socket.h>
#include <linux/workqueue.h>
#include <net/net_namespace.h>
#include <net/sock.h>

#define DIAG_SVC_ID		0x1001

#define MODEM_INST_BASE		0
#define LPASS_INST_BASE		64

#define INST_ID_CNTL		0
#define INST_ID_DATA		2
#define INST_ID_DCI		4

#define DIAG_SINK_BUF_SIZE	0x4400

struct diag_sink {
	struct socket *sock;
	struct work_struct work;
	u32 instance;
};

static const u32 diag_sink_instances[] = {
	MODEM_INST_BASE + INST_ID_CNTL,
	MODEM_INST_BASE + INST_ID_DATA,
	MODEM_INST_BASE + INST_ID_DCI,
	LPASS_INST_BASE + INST_ID_CNTL,
	LPASS_INST_BASE + INST_ID_DATA,
	LPASS_INST_BASE + INST_ID_DCI,
};

static struct diag_sink diag_sinks[ARRAY_SIZE(diag_sink_instances)];
static struct workqueue_struct *diag_sink_wq;
static void *diag_sink_buf;
static DEFINE_MUTEX(diag_sink_buf_lock);

static void diag_sink_drain(struct work_struct *work)
{
	struct diag_sink *sink = container_of(work, struct diag_sink, work);
	struct msghdr msg = { .msg_flags = MSG_DONTWAIT };
	struct kvec iv;
	int ret;

	mutex_lock(&diag_sink_buf_lock);
	do {
		iv.iov_base = diag_sink_buf;
		iv.iov_len = DIAG_SINK_BUF_SIZE;
		ret = kernel_recvmsg(sink->sock, &msg, &iv, 1, iv.iov_len,
				     MSG_DONTWAIT);
	} while (ret > 0 || ret == -ENETRESET);
	mutex_unlock(&diag_sink_buf_lock);
}

static void diag_sink_data_ready(struct sock *sk)
{
	struct diag_sink *sink;
	unsigned long flags;

	/* Called from the glink interrupt */
	read_lock_irqsave(&sk->sk_callback_lock, flags);
	sink = sk->sk_user_data;
	if (sink)
		queue_work(diag_sink_wq, &sink->work);
	read_unlock_irqrestore(&sk->sk_callback_lock, flags);
}

static int diag_sink_open(struct diag_sink *sink)
{
	struct sockaddr_qrtr sq = { .sq_family = AF_QIPCRTR };
	struct qrtr_ctrl_pkt pkt = {};
	struct msghdr msg = {};
	struct kvec iv = { &pkt, sizeof(pkt) };
	int ret;

	ret = sock_create_kern(&init_net, AF_QIPCRTR, SOCK_DGRAM, PF_QIPCRTR,
			       &sink->sock);
	if (ret)
		return ret;

	/* Our node, then bind to port 0 so QRTR picks a port */
	ret = kernel_getsockname(sink->sock, (struct sockaddr *)&sq);
	if (ret < 0)
		goto release;
	sq.sq_port = 0;
	ret = kernel_bind(sink->sock, (struct sockaddr *)&sq, sizeof(sq));
	if (ret)
		goto release;
	ret = kernel_getsockname(sink->sock, (struct sockaddr *)&sq);
	if (ret < 0)
		goto release;

	INIT_WORK(&sink->work, diag_sink_drain);
	write_lock_irq(&sink->sock->sk->sk_callback_lock);
	sink->sock->sk->sk_user_data = sink;
	sink->sock->sk->sk_data_ready = diag_sink_data_ready;
	sink->sock->sk->sk_error_report = diag_sink_data_ready;
	write_unlock_irq(&sink->sock->sk->sk_callback_lock);

	/* Announce the server to the name service, as diagfwd_socket did */
	pkt.cmd = cpu_to_le32(QRTR_TYPE_NEW_SERVER);
	pkt.server.service = cpu_to_le32(DIAG_SVC_ID);
	pkt.server.instance = cpu_to_le32(sink->instance);
	pkt.server.node = cpu_to_le32(sq.sq_node);
	pkt.server.port = cpu_to_le32(sq.sq_port);

	sq.sq_port = QRTR_PORT_CTRL;
	msg.msg_name = &sq;
	msg.msg_namelen = sizeof(sq);

	ret = kernel_sendmsg(sink->sock, &msg, &iv, 1, sizeof(pkt));
	if (ret < 0)
		goto release;

	return 0;

release:
	sock_release(sink->sock);
	sink->sock = NULL;
	return ret;
}

static void diag_sink_close_all(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(diag_sinks); i++) {
		if (!diag_sinks[i].sock)
			continue;
		sock_release(diag_sinks[i].sock);
		diag_sinks[i].sock = NULL;
	}
}

static int __init diag_sink_init(void)
{
	int i, ret;

	diag_sink_buf = kmalloc(DIAG_SINK_BUF_SIZE, GFP_KERNEL);
	if (!diag_sink_buf)
		return -ENOMEM;

	diag_sink_wq = alloc_workqueue("diag_qrtr_sink", WQ_UNBOUND, 1);
	if (!diag_sink_wq) {
		kfree(diag_sink_buf);
		return -ENOMEM;
	}

	for (i = 0; i < ARRAY_SIZE(diag_sinks); i++) {
		diag_sinks[i].instance = diag_sink_instances[i];
		ret = diag_sink_open(&diag_sinks[i]);
		if (ret)
			pr_err("diag_qrtr_sink: instance %u: %d\n",
			       diag_sinks[i].instance, ret);
	}

	pr_info("diag_qrtr_sink: draining the remote diag channels\n");
	return 0;
}
/* After QRTR and its name service */
late_initcall(diag_sink_init);

static void __exit diag_sink_exit(void)
{
	diag_sink_close_all();
	destroy_workqueue(diag_sink_wq);
	kfree(diag_sink_buf);
}
module_exit(diag_sink_exit);

MODULE_DESCRIPTION("Drain the Qualcomm diag QRTR channels");
MODULE_LICENSE("GPL");
