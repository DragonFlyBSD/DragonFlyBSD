/*-
 * Copyright (c) 2014, Bryan Venteicher <bryanv@FreeBSD.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice unmodified, this list of conditions, and the following
 *    disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/* Driver for VirtIO console devices. */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/caps.h>
#include <sys/conf.h>
#include <sys/devfs.h>
#include <sys/endian.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/proc.h>
#include <sys/signalvar.h>
#include <sys/serialize.h>
#include <sys/sglist.h>
#include <sys/systm.h>
#include <sys/taskqueue.h>
#include <sys/sysctl.h>
#include <sys/tty.h>
#include <sys/ttydefaults.h>
#include <sys/ucred.h>

#include <machine/atomic.h>

#include <dev/virtual/virtio/console/virtio_console.h>
#include <dev/virtual/virtio/virtio/virtio.h>
#include <dev/virtual/virtio/virtio/virtqueue.h>
#include "virtio_if.h"

#define VTCON_MAX_PORTS 32
#define VTCON_BULK_BUFSZ 128
#define VTCON_CTRL_BUFSZ 128

struct vtcon_port {
	struct vtcon_softc	*vtcport_sc;
	struct tty		*vtcport_tty;
	struct winsize		 size;
	struct virtqueue	*vtcport_invq;
	struct virtqueue	*vtcport_outvq;
	char			*vtcport_txbuf;
	int			 vtcport_id;
	bool			 populated;
	bool			 present;
	char			 name[VTCON_CTRL_BUFSZ];
};

struct vtcon_softc {
	device_t		 vtcon_dev;

	uint64_t		 vtcon_features;
	uint32_t		 vtcon_max_ports;
	volatile u_int		 vtcon_detaching;
	uint32_t		 vtcon_flags;
#define VTCON_FLAG_SIZE		0x02
#define VTCON_FLAG_MULTIPORT	0x04

	/*
	 * Ports can be added and removed during runtime, but we have
	 * to allocate all the virtqueues during attach. This array is
	 * indexed by the port ID.
	 */
	struct vtcon_port	*vtcon_ports;

	struct sysctl_ctx_list	 vtcon_sysctl_ctx;
	struct task		 vtcon_ctrl_task;
	struct virtqueue	*vtcon_ctrl_rxvq;
	struct virtqueue	*vtcon_ctrl_txvq;
	struct lwkt_serialize	 vtcon_ctrl_tx_slz;
};

#define VTCON_CTRL_TX_LOCK(_sc)		lwkt_serialize_enter(&(_sc)->vtcon_ctrl_tx_slz)
#define VTCON_CTRL_TX_UNLOCK(_sc)	lwkt_serialize_exit(&(_sc)->vtcon_ctrl_tx_slz)
#define VTCON_FEATURES			(VIRTIO_CONSOLE_F_MULTIPORT | \
					 VIRTIO_CONSOLE_F_SIZE)

static struct virtio_feature_desc vtcon_feature_desc[] = {
	{ VIRTIO_CONSOLE_F_SIZE,	"ConsoleSize"	},
	{ VIRTIO_CONSOLE_F_MULTIPORT,	"MultiplePorts"	},
	{ VIRTIO_CONSOLE_F_EMERG_WRITE,	"EmergencyWrite" },
	{ 0, NULL }
};

static int	 vtcon_probe(device_t);
static int	 vtcon_attach(device_t);
static int	 vtcon_detach(device_t);
static int	 vtcon_attach_completed(device_t);
static int	 vtcon_config_change(device_t);
static int	 vtcon_setup_features(struct vtcon_softc *);
static int	 vtcon_alloc_scports(struct vtcon_softc *);
static int	 vtcon_alloc_virtqueues(struct vtcon_softc *);
static void	 vtcon_read_config(struct vtcon_softc *,
		     struct virtio_console_config *);
static void	 vtcon_determine_max_ports(struct vtcon_softc *,
		     struct virtio_console_config *);
static int	 vtcon_ctrl_event_populate(struct vtcon_softc *);
static void	 vtcon_ctrl_send_control(struct vtcon_softc *, uint32_t,
		     uint16_t, uint16_t);
static void	 vtcon_ctrl_task_cb(void *, int);
static void	 vtcon_ctrl_event_intr(void *);
static int	 vtcon_port_create(struct vtcon_softc *, int);
static void	 vtcon_port_remove(struct vtcon_port *);
static bool	 vtcon_port_busy(struct tty *);
static void	 vtcon_port_drain_bufs(struct virtqueue *);
static void	 vtcon_port_intr(void *);
static void	 vtcon_tx_intr(void *);
static void	 vtcon_tty_start(struct tty *);

static d_open_t		vtcon_open;
static d_close_t	vtcon_close;
static d_ioctl_t	vtcon_ioctl;

static struct dev_ops vtcon_ops = {
	{ "vcon", 0, D_TTY | D_MPSAFE },
	.d_open = vtcon_open,
	.d_close = vtcon_close,
	.d_read = ttyread,
	.d_write = ttywrite,
	.d_ioctl = vtcon_ioctl,
	.d_kqfilter = ttykqfilter,
	.d_revoke = ttyrevoke
};

static device_method_t vtcon_methods[] = {
	/* Device methods. */
	DEVMETHOD(device_probe,		vtcon_probe),
	DEVMETHOD(device_attach,	vtcon_attach),
	DEVMETHOD(device_detach,	vtcon_detach),

	/* VirtIO methods. */
	DEVMETHOD(virtio_attach_completed, vtcon_attach_completed),
	DEVMETHOD(virtio_config_change,	vtcon_config_change),

	DEVMETHOD_END
};

static driver_t vtcon_driver = {
	"vcon",
	vtcon_methods,
	sizeof(struct vtcon_softc)
};

static devclass_t vtcon_devclass;

VIRTIO_DRIVER_MODULE(virtio_console, vtcon_driver,
    vtcon_devclass, NULL, NULL);
MODULE_VERSION(virtio_console, 1);
MODULE_DEPEND(virtio_console, virtio, 1, 1, 1);

static int
vtcon_probe(device_t dev)
{
	if (!virtio_bus_is_modern(dev) ||
	    virtio_get_device_type(dev) != VIRTIO_ID_CONSOLE)
		return (ENXIO);
	device_set_desc(dev, "VirtIO Console Adapter");
	return (BUS_PROBE_DEFAULT);
}

static int
vtcon_attach(device_t dev)
{
	struct vtcon_softc *sc;
	struct virtio_console_config concfg;
	int error;

	sc = device_get_softc(dev);
	sc->vtcon_dev = dev;
	sysctl_ctx_init(&sc->vtcon_sysctl_ctx);
	virtio_set_feature_desc(dev, vtcon_feature_desc);

	lwkt_serialize_init(&sc->vtcon_ctrl_tx_slz);
	TASK_INIT(&sc->vtcon_ctrl_task, 0, vtcon_ctrl_task_cb, sc);

	error = vtcon_setup_features(sc);
	if (error) {
		device_printf(dev, "cannot setup features\n");
		goto fail;
	}

	vtcon_read_config(sc, &concfg);
	vtcon_determine_max_ports(sc, &concfg);

	error = vtcon_alloc_scports(sc);
	if (error) {
		device_printf(dev, "cannot allocate softc port structures\n");
		goto fail;
	}

	error = vtcon_alloc_virtqueues(sc);
	if (error) {
		device_printf(dev, "cannot allocate virtqueues\n");
		goto fail;
	}

	for (int i = 0; i < sc->vtcon_max_ports; i++) {
		struct vtcon_port *port = &sc->vtcon_ports[i];
		char name[24];

		ksnprintf(name, sizeof(name), "port%d_name", i);
		SYSCTL_ADD_STRING(&sc->vtcon_sysctl_ctx,
		    SYSCTL_CHILDREN(device_get_sysctl_tree(dev)), OID_AUTO,
		    name, CTLFLAG_RD, port->name, sizeof(port->name),
		    "Host port name");
	}
	error = virtio_setup_intr(dev, 0);
fail:
	if (error)
		vtcon_detach(dev);
	return (error);
}

static int
vtcon_attach_completed(device_t dev)
{
	struct vtcon_softc *sc = device_get_softc(dev);
	int error;

	if (sc->vtcon_flags & VTCON_FLAG_MULTIPORT) {
		error = vtcon_ctrl_event_populate(sc);
		if (error)
			return (error);
		virtqueue_enable_intr(sc->vtcon_ctrl_rxvq);
		vtcon_ctrl_send_control(sc, VIRTIO_CONSOLE_BAD_ID,
		    VIRTIO_CONSOLE_DEVICE_READY, 1);
	} else {
		error = vtcon_port_create(sc, 0);
		if (error)
			return (error);
		vtcon_config_change(dev);
	}
	return (0);
}

static int
vtcon_detach(device_t dev)
{
	struct vtcon_softc *sc = device_get_softc(dev);
	struct vtcon_port *port;
	struct tty *tp;
	int i, last;

	atomic_store_rel_int(&sc->vtcon_detaching, 1);
	if (sc->vtcon_ports == NULL)
		return (0);
	taskqueue_drain(taskqueue_thread[0], &sc->vtcon_ctrl_task);
	for (i = 0; i < sc->vtcon_max_ports; i++) {
		tp = sc->vtcon_ports[i].vtcport_tty;
		if (tp == NULL)
			continue;
		lwkt_gettoken(&tp->t_token);
		if (vtcon_port_busy(tp)) {
			lwkt_reltoken(&tp->t_token);
			atomic_store_rel_int(&sc->vtcon_detaching, 0);
			vtcon_ctrl_event_intr(sc);
			return (EBUSY);
		}
		lwkt_reltoken(&tp->t_token);
	}

	/* Opens are blocked. Nothing below this point can veto detach. */
	for (i = 0; i < sc->vtcon_max_ports; i++)
		vtcon_port_remove(&sc->vtcon_ports[i]);
	virtio_teardown_intr(dev);
	taskqueue_drain(taskqueue_thread[0], &sc->vtcon_ctrl_task);
	virtio_stop(dev);
	sysctl_ctx_free(&sc->vtcon_sysctl_ctx);
	for (i = 0; i < sc->vtcon_max_ports; i++) {
		port = &sc->vtcon_ports[i];
		vtcon_port_drain_bufs(port->vtcport_invq);
		if (port->vtcport_txbuf != NULL) {
			last = 0;
			virtqueue_drain(port->vtcport_outvq, &last);
			kfree(port->vtcport_txbuf, M_DEVBUF);
		}
	}
	vtcon_port_drain_bufs(sc->vtcon_ctrl_rxvq);
	kfree(sc->vtcon_ports, M_DEVBUF);
	return (0);
}

static int
vtcon_negotiate_features(struct vtcon_softc *sc)
{
	device_t dev;
	uint64_t features;

	dev = sc->vtcon_dev;
	features = VTCON_FEATURES;

	sc->vtcon_features = virtio_negotiate_features(dev, features);
	return (virtio_finalize_features(dev));
}

static int
vtcon_setup_features(struct vtcon_softc *sc)
{
	device_t dev;
	int error;

	dev = sc->vtcon_dev;

	error = vtcon_negotiate_features(sc);
	if (error)
		return (error);

	if (virtio_with_feature(dev, VIRTIO_CONSOLE_F_SIZE))
		sc->vtcon_flags |= VTCON_FLAG_SIZE;
	if (virtio_with_feature(dev, VIRTIO_CONSOLE_F_MULTIPORT))
		sc->vtcon_flags |= VTCON_FLAG_MULTIPORT;

	return (0);
}

#define VTCON_GET_CONFIG(_dev, _feature, _field, _cfg)			\
	if (virtio_with_feature(_dev, _feature)) {			\
		virtio_read_device_config(_dev,				\
		    offsetof(struct virtio_console_config, _field),	\
		    &(_cfg)->_field, sizeof((_cfg)->_field));		\
	}

static void
vtcon_read_config(struct vtcon_softc *sc, struct virtio_console_config *concfg)
{
	device_t dev;

	dev = sc->vtcon_dev;

	bzero(concfg, sizeof(struct virtio_console_config));

	VTCON_GET_CONFIG(dev, VIRTIO_CONSOLE_F_SIZE, cols, concfg);
	VTCON_GET_CONFIG(dev, VIRTIO_CONSOLE_F_SIZE, rows, concfg);
	VTCON_GET_CONFIG(dev, VIRTIO_CONSOLE_F_MULTIPORT, max_nr_ports, concfg);
}

#undef VTCON_GET_CONFIG

static int
vtcon_alloc_scports(struct vtcon_softc *sc)
{
	struct vtcon_port *scport;
	int max, i;

	max = sc->vtcon_max_ports;

	sc->vtcon_ports = kmalloc(sizeof(struct vtcon_port) * max,
	    M_DEVBUF, M_NOWAIT | M_ZERO);
	if (sc->vtcon_ports == NULL)
		return (ENOMEM);

	for (i = 0; i < max; i++) {
		scport = &sc->vtcon_ports[i];
		scport->vtcport_sc = sc;
		scport->vtcport_id = i;
	}

	return (0);
}

static int
vtcon_alloc_virtqueues(struct vtcon_softc *sc)
{
	device_t dev;
	struct vq_alloc_info *info;
	struct vtcon_port *scport;
	int i, idx, portidx, nvqs, error;

	dev = sc->vtcon_dev;

	nvqs = sc->vtcon_max_ports * 2;
	if (sc->vtcon_flags & VTCON_FLAG_MULTIPORT)
		nvqs += 2;

	info = kmalloc(sizeof(struct vq_alloc_info) * nvqs, M_TEMP, M_NOWAIT);
	if (info == NULL)
		return (ENOMEM);

	for (i = 0, idx = 0, portidx = 0; i < nvqs / 2; i++, idx += 2) {
		if (i == 1) {
			/* The control virtqueues are after the first port. */
			VQ_ALLOC_INFO_INIT(&info[idx], 0,
			    vtcon_ctrl_event_intr, sc, &sc->vtcon_ctrl_rxvq,
			    "%s-control rx", device_get_nameunit(dev));
			VQ_ALLOC_INFO_INIT(&info[idx+1], 0,
			    NULL, sc, &sc->vtcon_ctrl_txvq,
			    "%s-control tx", device_get_nameunit(dev));
			continue;
		}

		scport = &sc->vtcon_ports[portidx];

		VQ_ALLOC_INFO_INIT(&info[idx], 0, vtcon_port_intr,
		    scport, &scport->vtcport_invq, "%s-port%d in",
		    device_get_nameunit(dev), portidx);
		VQ_ALLOC_INFO_INIT(&info[idx+1], 0, vtcon_tx_intr,
		    scport, &scport->vtcport_outvq, "%s-port%d out",
		    device_get_nameunit(dev), portidx);

		portidx++;
	}

	error = virtio_alloc_virtqueues(dev, nvqs, info);
	kfree(info, M_TEMP);

	return (error);
}

static void
vtcon_determine_max_ports(struct vtcon_softc *sc,
    struct virtio_console_config *concfg)
{

	if (sc->vtcon_flags & VTCON_FLAG_MULTIPORT) {
		sc->vtcon_max_ports =
		    min(concfg->max_nr_ports, VTCON_MAX_PORTS);
		if (sc->vtcon_max_ports == 0)
			sc->vtcon_max_ports = 1;
	} else
		sc->vtcon_max_ports = 1;
}

static int
vtcon_ctrl_event_enqueue(struct vtcon_softc *sc,
    struct virtio_console_control *control)
{
	struct sglist_seg segs[2];
	struct sglist sg;
	struct virtqueue *vq;
	int error;

	vq = sc->vtcon_ctrl_rxvq;

	sglist_init(&sg, 2, segs);
	error = sglist_append(&sg, control, VTCON_CTRL_BUFSZ);
	KASSERT(error == 0, ("%s: error %d adding control to sglist",
	    __func__, error));

	return (virtqueue_enqueue(vq, control, &sg, 0, sg.sg_nseg));
}

static int
vtcon_ctrl_event_create(struct vtcon_softc *sc)
{
	struct virtio_console_control *control;
	int error;

	control = kmalloc(VTCON_CTRL_BUFSZ, M_DEVBUF, M_ZERO | M_NOWAIT);
	if (control == NULL)
		return (ENOMEM);

	error = vtcon_ctrl_event_enqueue(sc, control);
	if (error)
		kfree(control, M_DEVBUF);

	return (error);
}

static void
vtcon_ctrl_event_requeue(struct vtcon_softc *sc,
    struct virtio_console_control *control)
{
	int error;

	bzero(control, VTCON_CTRL_BUFSZ);

	error = vtcon_ctrl_event_enqueue(sc, control);
	KASSERT(error == 0,
	    ("%s: cannot requeue control buffer %d", __func__, error));
}

static int
vtcon_ctrl_event_populate(struct vtcon_softc *sc)
{
	struct virtqueue *vq;
	int nbufs, error;

	vq = sc->vtcon_ctrl_rxvq;
	error = ENOSPC;

	for (nbufs = 0; !virtqueue_full(vq); nbufs++) {
		error = vtcon_ctrl_event_create(sc);
		if (error)
			break;
	}

	if (nbufs > 0) {
		virtqueue_notify(vq);
		error = 0;
	}

	return (error);
}

static void
vtcon_ctrl_poll(struct vtcon_softc *sc,
    struct virtio_console_control *control)
{
	struct sglist_seg segs[2];
	struct sglist sg;
	struct virtqueue *vq;
	int error;

	vq = sc->vtcon_ctrl_txvq;

	sglist_init(&sg, 2, segs);
	error = sglist_append(&sg, control,
	    sizeof(struct virtio_console_control));
	KASSERT(error == 0, ("%s: error %d adding control to sglist",
	    __func__, error));

	VTCON_CTRL_TX_LOCK(sc);
	KASSERT(virtqueue_empty(vq),
	    ("%s: virtqueue is not empty", __func__));
	error = virtqueue_enqueue(vq, control, &sg, sg.sg_nseg, 0);
	if (error == 0) {
		virtqueue_notify(vq);
		virtqueue_poll(vq, NULL);
	}
	VTCON_CTRL_TX_UNLOCK(sc);
}

static void
vtcon_ctrl_send_control(struct vtcon_softc *sc, uint32_t portid,
    uint16_t event, uint16_t value)
{
	struct virtio_console_control control;

	if ((sc->vtcon_flags & VTCON_FLAG_MULTIPORT) == 0)
		return;

	control.id = htole32(portid);
	control.event = htole16(event);
	control.value = htole16(value);

	vtcon_ctrl_poll(sc, &control);
}

static int
vtcon_port_enqueue_buf(struct vtcon_port *port, void *buf, size_t len)
{
	struct sglist_seg segs[2];
	struct sglist sg;
	struct virtqueue *vq;
	int error;

	vq = port->vtcport_invq;

	sglist_init(&sg, 2, segs);
	error = sglist_append(&sg, buf, len);
	KASSERT(error == 0,
	    ("%s: error %d adding buffer to sglist", __func__, error));

	error = virtqueue_enqueue(vq, buf, &sg, 0, sg.sg_nseg);

	return (error);
}

static int
vtcon_port_create_buf(struct vtcon_port *port)
{
	void *buf;
	int error;

	buf = kmalloc(VTCON_BULK_BUFSZ, M_DEVBUF, M_ZERO | M_NOWAIT);
	if (buf == NULL)
		return (ENOMEM);

	error = vtcon_port_enqueue_buf(port, buf, VTCON_BULK_BUFSZ);
	if (error)
		kfree(buf, M_DEVBUF);

	return (error);
}

static void
vtcon_port_requeue_buf(struct vtcon_port *port, void *buf)
{
	int error;

	error = vtcon_port_enqueue_buf(port, buf, VTCON_BULK_BUFSZ);
	KASSERT(error == 0,
	    ("%s: cannot requeue input buffer %d", __func__, error));
}

static int
vtcon_port_populate(struct vtcon_port *port)
{
	struct virtqueue *vq;
	int nbufs, error;

	vq = port->vtcport_invq;
	error = ENOSPC;

	for (nbufs = 0; !virtqueue_full(vq); nbufs++) {
		error = vtcon_port_create_buf(port);
		if (error)
			break;
	}

	if (nbufs > 0) {
		virtqueue_notify(vq);
		error = 0;
	}

	return (error);
}

static void
vtcon_port_drain_bufs(struct virtqueue *vq)
{
	void *buf;
	int last;

	if (vq == NULL)
		return;
	last = 0;

	while ((buf = virtqueue_drain(vq, &last)) != NULL)
		kfree(buf, M_DEVBUF);
}

static void
vtcon_port_change_size(struct vtcon_port *port, uint16_t cols, uint16_t rows)
{
	struct tty *tp = port->vtcport_tty;
	struct winsize sz = { .ws_col = cols, .ws_row = rows };

	if (tp == NULL)
		return;
	lwkt_gettoken(&tp->t_token);
	port->size = sz;
	if (bcmp(&tp->t_winsize, &sz, sizeof(sz))) {
		tp->t_winsize = sz;
		if (tp->t_pgrp != NULL)
			pgsignal(tp->t_pgrp, SIGWINCH, 1);
	}
	lwkt_reltoken(&tp->t_token);
}

static int
vtcon_config_change(device_t dev)
{
	struct vtcon_softc *sc = device_get_softc(dev);
	struct virtio_console_config cfg;

	if ((sc->vtcon_flags & (VTCON_FLAG_SIZE | VTCON_FLAG_MULTIPORT)) ==
	    VTCON_FLAG_SIZE) {
		vtcon_read_config(sc, &cfg);
		vtcon_port_change_size(&sc->vtcon_ports[0], cfg.cols, cfg.rows);
	}
	return (0);
}

/* A session can keep a removed port alive after the last close. */
static void
vtcon_unhold(struct tty *tp)
{
	struct vtcon_port *port = tp->t_dev->si_drv1;

	if (--tp->t_refs == 0 && !port->present)
		vtcon_ctrl_event_intr(port->vtcport_sc);
}

/* Caller holds the tty token. */
static bool
vtcon_port_busy(struct tty *tp)
{
	return ((tp->t_state & TS_ISOPEN) || tp->t_refs);
}

/* Keep queues and their DMA buffers alive across port removal and reuse. */
static int
vtcon_port_create(struct vtcon_softc *sc, int id)
{
	struct vtcon_port *port = &sc->vtcon_ports[id];
	struct tty *tp = port->vtcport_tty;
	bool reuse = tp != NULL;
	int unit = device_get_unit(sc->vtcon_dev);
	cdev_t cdev;
	int error;

	if (reuse) {
		lwkt_gettoken(&tp->t_token);
		if (tp->t_dev != NULL || vtcon_port_busy(tp)) {
			lwkt_reltoken(&tp->t_token);
			return (EBUSY);
		}
		lwkt_reltoken(&tp->t_token);
	}

	if (!port->populated) {
		error = vtcon_port_populate(port);
		if (error)
			return (error);
		port->vtcport_txbuf = kmalloc(PAGE_SIZE, M_DEVBUF, M_WAITOK);
		port->populated = true;
	}
	/* Publish the node only after both driver pointers are valid. */
	cdev = make_only_dev(&vtcon_ops, unit * VTCON_MAX_PORTS + id,
	    UID_ROOT, GID_WHEEL, 0600, id == 0 ? "vcon%d" : "vcon%d.%d",
	    unit, id);
	if (cdev == NULL)
		return (ENOMEM);

	if (!reuse) {
		ttymalloc(&tp);
		port->vtcport_tty = tp;
	}
	lwkt_gettoken(&tp->t_token);
	if (reuse)
		ttyregister(tp);
	tp->t_oproc = vtcon_tty_start;
	tp->t_unhold = vtcon_unhold;
	tp->t_stop = nottystop;
	tp->t_dev = cdev;
	port->present = true;
	cdev->si_tty = tp;
	cdev->si_drv1 = port;
	lwkt_reltoken(&tp->t_token);

	devfs_create_dev(cdev, UID_ROOT, GID_WHEEL, 0600);
	virtqueue_enable_intr(port->vtcport_outvq);
	vtcon_port_intr(port);
	return (0);
}

static void
vtcon_port_remove(struct vtcon_port *port)
{
	struct tty *tp = port->vtcport_tty;
	cdev_t cdev;

	if (tp == NULL)
		return;
	lwkt_gettoken(&tp->t_token);
	port->present = false;
	port->name[0] = '\0';
	cdev = tp->t_dev;
	bzero(&port->size, sizeof(port->size));
	if (cdev != NULL && vtcon_port_busy(tp)) {
		/* Physical removal hangs up even a local or flow-controlled tty. */
		tp->t_cflag &= ~(CLOCAL | MDMBUF);
		tp->t_state &= ~TS_BUSY;
		ttymodem(tp, 0);
		wakeup(TSA_CARR_ON(tp));
		ttwakeup(tp);
		ttwwakeup(tp);
		lwkt_reltoken(&tp->t_token);
		return;
	}
	if (cdev != NULL) {
		cdev->si_drv1 = NULL;
		tp->t_unhold = NULL;
		tp->t_dev = NULL;
		tp->t_oproc = NULL;
		ttyunregister(tp);
	}
	lwkt_reltoken(&tp->t_token);
	if (cdev != NULL) {
		destroy_dev(cdev);
		devfs_config();
		release_dev(cdev);
	}
}

static void
vtcon_ctrl_process_event(struct vtcon_softc *sc,
    struct virtio_console_control *control, void *data, size_t data_len)
{
	struct vtcon_port *port;
	struct tty *tp;
	uint32_t id;
	uint16_t event, value;
	int error;

	id = le32toh(control->id);
	event = le16toh(control->event);
	value = le16toh(control->value);
	if (id >= sc->vtcon_max_ports) {
		if (event == VIRTIO_CONSOLE_PORT_ADD)
			vtcon_ctrl_send_control(sc, id, VIRTIO_CONSOLE_PORT_READY, 0);
		return;
	}
	port = &sc->vtcon_ports[id];
	tp = port->vtcport_tty;
	if (event != VIRTIO_CONSOLE_PORT_ADD && !port->present)
		return;

	switch (event) {
	case VIRTIO_CONSOLE_PORT_ADD:
		error = vtcon_port_create(sc, id);
		vtcon_ctrl_send_control(sc, id, VIRTIO_CONSOLE_PORT_READY,
		    error == 0);
		break;
	case VIRTIO_CONSOLE_PORT_REMOVE:
		vtcon_port_remove(port);
		break;
	case VIRTIO_CONSOLE_CONSOLE_PORT:
		if (value != 0)
			vtcon_ctrl_send_control(sc, id, VIRTIO_CONSOLE_PORT_OPEN, 1);
		break;
	case VIRTIO_CONSOLE_RESIZE:
		if (data_len >= 4) {
			uint16_t size[2];

			bcopy(data, size, sizeof(size));
			vtcon_port_change_size(port, le16toh(size[0]),
			    le16toh(size[1]));
		}
		break;
	case VIRTIO_CONSOLE_PORT_OPEN:
		lwkt_gettoken(&tp->t_token);
		ttymodem(tp, value != 0);
		lwkt_reltoken(&tp->t_token);
		break;
	case VIRTIO_CONSOLE_PORT_NAME:
		if (data_len > 0) {
			data_len = min(data_len, sizeof(port->name) - 1);
			bcopy(data, port->name, data_len);
			port->name[data_len] = '\0';
		}
		break;
	}
}

static void
vtcon_ctrl_task_cb(void *xsc, int pending)
{
	struct vtcon_softc *sc;
	struct virtqueue *vq;
	struct virtio_console_control *control;
	int detached;
	uint32_t len;

	sc = xsc;
	for (int i = 0; i < sc->vtcon_max_ports; i++) {
		struct vtcon_port *port = &sc->vtcon_ports[i];

		if (!port->present && port->vtcport_tty != NULL)
			vtcon_port_remove(port);
	}
	vq = sc->vtcon_ctrl_rxvq;
	virtqueue_disable_intr(vq);

	while ((detached = atomic_load_acq_int(&sc->vtcon_detaching)) == 0) {
		control = virtqueue_dequeue(vq, &len);
		if (control == NULL)
			break;

		if (len >= sizeof(*control) && len <= VTCON_CTRL_BUFSZ)
			vtcon_ctrl_process_event(sc, control, control + 1,
			    len - sizeof(*control));
		vtcon_ctrl_event_requeue(sc, control);
	}

	if (!detached) {
		virtqueue_notify(vq);
		if (virtqueue_enable_intr(vq) != 0)
			taskqueue_enqueue(taskqueue_thread[0],
			    &sc->vtcon_ctrl_task);
	}
}

static void
vtcon_ctrl_event_intr(void *xsc)
{
	struct vtcon_softc *sc;

	sc = xsc;
	if (sc->vtcon_ctrl_rxvq != NULL &&
	    atomic_load_acq_int(&sc->vtcon_detaching) == 0)
		taskqueue_enqueue(taskqueue_thread[0], &sc->vtcon_ctrl_task);
}

static void
vtcon_port_in(struct vtcon_port *port)
{
	struct virtqueue *vq;
	struct tty *tp;
	char *buf;
	uint32_t len;
	int i, deq;

	tp = port->vtcport_tty;
	vq = port->vtcport_invq;

again:
	deq = 0;

	while ((buf = virtqueue_dequeue(vq, &len)) != NULL) {
		if (port->present && (tp->t_state & TS_ISOPEN)) {
			len = min(len, VTCON_BULK_BUFSZ);
			for (i = 0; i < len; i++)
				(*linesw[tp->t_line].l_rint)((u_char)buf[i], tp);
		}
		vtcon_port_requeue_buf(port, buf);
		deq++;
	}

	if (deq > 0)
		virtqueue_notify(vq);

	if (virtqueue_enable_intr(vq) != 0)
		goto again;
}

static void
vtcon_port_intr(void *arg)
{
	struct vtcon_port *port = arg;
	struct tty *tp = port->vtcport_tty;

	if (tp == NULL)
		return;
	lwkt_gettoken(&tp->t_token);
	if (port->populated) {
		virtqueue_disable_intr(port->vtcport_invq);
		vtcon_port_in(port);
	}
	lwkt_reltoken(&tp->t_token);
}

static void
vtcon_tty_start(struct tty *tp)
{
	struct vtcon_port *port;
	struct virtqueue *vq;
	struct sglist_seg segs[2];
	struct sglist sg;
	int error, len;

	lwkt_gettoken(&tp->t_token);
	if (tp->t_dev == NULL)
		goto out;
	port = tp->t_dev->si_drv1;
	vq = port->vtcport_outvq;

	/* Keep one page in flight so the tty never allocates in start. */
	virtqueue_dequeue(vq, NULL);
	if (port->present && !(tp->t_state & (TS_TIMEOUT | TS_TTSTOP)) &&
	    tp->t_outq.c_cc && virtqueue_empty(vq)) {
		len = clist_qtob(&tp->t_outq, port->vtcport_txbuf, PAGE_SIZE);
		sglist_init(&sg, NELEM(segs), segs);
		error = sglist_append(&sg, port->vtcport_txbuf, len);
		KASSERT(error == 0, ("cannot map console output"));
		error = virtqueue_enqueue(vq, port, &sg, sg.sg_nseg, 0);
		KASSERT(error == 0, ("cannot queue console output"));
		virtqueue_notify(vq);
	}
	if (!port->present || virtqueue_empty(vq))
		tp->t_state &= ~TS_BUSY;
	else
		tp->t_state |= TS_BUSY;
	ttwwakeup(tp);
out:
	lwkt_reltoken(&tp->t_token);
}

static void
vtcon_tx_intr(void *arg)
{
	struct vtcon_port *port = arg;

	if (port->vtcport_tty != NULL)
		vtcon_tty_start(port->vtcport_tty);
}

static int
vtcon_open(struct dev_open_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct vtcon_port *port;
	struct tty *tp = dev->si_tty;
	bool first_open;
	int error;

	if (tp == NULL)
		return (ENXIO);

	lwkt_gettoken(&tp->t_token);
	port = dev->si_drv1;
	if (port == NULL || !port->present ||
	    atomic_load_acq_int(&port->vtcport_sc->vtcon_detaching)) {
		lwkt_reltoken(&tp->t_token);
		return (ENXIO);
	}
	first_open = ((tp->t_state & TS_ISOPEN) == 0);
	if (first_open) {
		tp->t_state |= TS_CARR_ON;
		ttychars(tp);
		tp->t_iflag = TTYDEF_IFLAG;
		tp->t_oflag = TTYDEF_OFLAG;
		tp->t_cflag = TTYDEF_CFLAG | CLOCAL;
		tp->t_lflag = TTYDEF_LFLAG;
		tp->t_ispeed = tp->t_ospeed = TTYDEF_SPEED;
		ttsetwater(tp);
	} else if ((tp->t_state & TS_XCLUDE) != 0 &&
	    caps_priv_check(ap->a_cred, SYSCAP_RESTRICTEDROOT)) {
		lwkt_reltoken(&tp->t_token);
		return (EBUSY);
	}
	ttyhold(tp);
	error = (*linesw[tp->t_line].l_open)(dev, tp);
	if (error == 0 && first_open) {
		tp->t_winsize = port->size;
		vtcon_ctrl_send_control(port->vtcport_sc, port->vtcport_id,
		    VIRTIO_CONSOLE_PORT_OPEN, 1);
	}
	ttyunhold(tp);
	lwkt_reltoken(&tp->t_token);
	return (error);
}

static int
vtcon_close(struct dev_close_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct vtcon_port *port;
	struct tty *tp = dev->si_tty;

	if (tp == NULL)
		return (0);

	lwkt_gettoken(&tp->t_token);
	port = dev->si_drv1;
	if (port == NULL) {
		lwkt_reltoken(&tp->t_token);
		return (0);
	}
	ttyhold(tp);
	if ((tp->t_state & TS_ISOPEN) != 0) {
		(*linesw[tp->t_line].l_close)(tp, ap->a_fflag);
		ttyclose(tp);
	}
	if (port->present)
		vtcon_ctrl_send_control(port->vtcport_sc, port->vtcport_id,
		    VIRTIO_CONSOLE_PORT_OPEN, 0);
	else
		vtcon_ctrl_event_intr(port->vtcport_sc);
	ttyunhold(tp);
	lwkt_reltoken(&tp->t_token);
	return (0);
}

static int
vtcon_ioctl(struct dev_ioctl_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct vtcon_port *port;
	struct tty *tp = dev->si_tty;
	int error;

	if (tp == NULL)
		return (ENXIO);

	lwkt_gettoken(&tp->t_token);
	port = dev->si_drv1;
	if (port == NULL || !port->present ||
	    atomic_load_acq_int(&port->vtcport_sc->vtcon_detaching)) {
		lwkt_reltoken(&tp->t_token);
		return (ENXIO);
	}
	ttyhold(tp);
	error = (*linesw[tp->t_line].l_ioctl)(tp, ap->a_cmd, ap->a_data,
	    ap->a_fflag, ap->a_cred);
	if (error == ENOIOCTL)
		error = ttioctl(tp, ap->a_cmd, ap->a_data, ap->a_fflag);
	ttyunhold(tp);
	lwkt_reltoken(&tp->t_token);
	return (error == ENOIOCTL ? ENOTTY : error);
}
