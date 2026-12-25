/*-
 * SPDX-License-Identifier: BSD-2-Clause-FreeBSD
 *
 * Copyright (c) 2013, Bryan Venteicher <bryanv@FreeBSD.org>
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
 *
 * $FreeBSD: head/sys/dev/virtio/random/virtio_random.c 338324 2018-08-26 12:51:46Z markm $
 */

/* Driver for VirtIO entropy device. */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/thread.h>
#include <sys/sglist.h>
#include <sys/callout.h>
#include <sys/random.h>
#include <sys/serialize.h>
#include <sys/systm.h>
#include <sys/bus.h>

#include <dev/virtual/virtio/virtio/virtio.h>
#include <dev/virtual/virtio/virtio/virtqueue.h>
#include "virtio_if.h"

struct vtrnd_softc {
	device_t		 vtrnd_dev;
	uint64_t		 vtrnd_features;
	struct callout		 vtrnd_callout;
	struct lwkt_serialize	 vtrnd_slz;
	uint32_t		 vtrnd_value;
	struct virtqueue	*vtrnd_vq;
};

static int	vtrnd_modevent(module_t, int, void *);

static int	vtrnd_probe(device_t);
static int	vtrnd_attach(device_t);
static int	vtrnd_detach(device_t);
static int	vtrnd_attach_completed(device_t);

static int	vtrnd_negotiate_features(struct vtrnd_softc *);
static int	vtrnd_alloc_virtqueue(struct vtrnd_softc *);
static void	vtrnd_intr(void *);
static void	vtrnd_timer(void *);

#define VTRND_FEATURES	0

static struct virtio_feature_desc vtrnd_feature_desc[] = {
	{ 0, NULL }
};

static device_method_t vtrnd_methods[] = {
	/* Device methods. */
	DEVMETHOD(device_probe,		vtrnd_probe),
	DEVMETHOD(device_attach,	vtrnd_attach),
	DEVMETHOD(device_detach,	vtrnd_detach),
	DEVMETHOD(virtio_attach_completed, vtrnd_attach_completed),

	DEVMETHOD_END
};

static driver_t vtrnd_driver = {
	"vtrnd",
	vtrnd_methods,
	sizeof(struct vtrnd_softc)
};
static devclass_t vtrnd_devclass;

VIRTIO_DRIVER_MODULE(virtio_random, vtrnd_driver, vtrnd_devclass,
    vtrnd_modevent, NULL);
MODULE_VERSION(virtio_random, 1);
MODULE_DEPEND(virtio_random, virtio, 1, 1, 1);

static int
vtrnd_modevent(module_t mod, int type, void *unused)
{
	int error;

	switch (type) {
	case MOD_LOAD:
	case MOD_UNLOAD:
	case MOD_SHUTDOWN:
		error = 0;
		break;
	default:
		error = EOPNOTSUPP;
		break;
	}

	return (error);
}

static int
vtrnd_probe(device_t dev)
{

	if (virtio_get_device_type(dev) != VIRTIO_ID_ENTROPY)
		return (ENXIO);

	device_set_desc(dev, "VirtIO Entropy Adapter");

	return (BUS_PROBE_DEFAULT);
}

static int
vtrnd_attach(device_t dev)
{
	struct vtrnd_softc *sc;
	int error;

	sc = device_get_softc(dev);
	sc->vtrnd_dev = dev;

	lwkt_serialize_init(&sc->vtrnd_slz);
	callout_init_mp(&sc->vtrnd_callout);

	virtio_set_feature_desc(dev, vtrnd_feature_desc);
	error = vtrnd_negotiate_features(sc);
	if (error != 0)
		goto fail;

	error = vtrnd_alloc_virtqueue(sc);
	if (error) {
		device_printf(dev, "cannot allocate virtqueue\n");
		goto fail;
	}
	error = virtio_setup_intr(dev, 0);

fail:
	if (error)
		vtrnd_detach(dev);

	return (error);
}

static int
vtrnd_attach_completed(device_t dev)
{
	struct vtrnd_softc *sc;

	sc = device_get_softc(dev);
	virtqueue_enable_intr(sc->vtrnd_vq);
	callout_reset(&sc->vtrnd_callout, 5 * hz, vtrnd_timer, sc);

	return (0);
}

static int
vtrnd_detach(device_t dev)
{
	struct vtrnd_softc *sc;
	int last = 0;

	sc = device_get_softc(dev);

	virtio_teardown_intr(dev);
	callout_terminate(&sc->vtrnd_callout);
	virtio_stop(dev);
	if (sc->vtrnd_vq != NULL)
		virtqueue_drain(sc->vtrnd_vq, &last);

	return (0);
}

static int
vtrnd_negotiate_features(struct vtrnd_softc *sc)
{
	device_t dev;
	uint64_t features;

	dev = sc->vtrnd_dev;
	features = VTRND_FEATURES;

	sc->vtrnd_features = virtio_negotiate_features(dev, features);
	return (virtio_finalize_features(dev));
}

static int
vtrnd_alloc_virtqueue(struct vtrnd_softc *sc)
{
	device_t dev;
	struct vq_alloc_info vq_info;

	dev = sc->vtrnd_dev;

	VQ_ALLOC_INFO_INIT(&vq_info, 0, vtrnd_intr, sc, &sc->vtrnd_vq,
	    "%s request", device_get_nameunit(dev));

	return (virtio_alloc_virtqueues(dev, 1, &vq_info));
}

static void
vtrnd_timer(void *arg)
{
	struct vtrnd_softc *sc = arg;
	struct sglist_seg seg;
	struct sglist sg;

	lwkt_serialize_enter(&sc->vtrnd_slz);
	sglist_init(&sg, 1, &seg);
	if (sglist_append(&sg, &sc->vtrnd_value, sizeof(sc->vtrnd_value)) == 0 &&
	    virtqueue_enqueue(sc->vtrnd_vq, sc, &sg, 0, 1) == 0)
		virtqueue_notify(sc->vtrnd_vq);
	else
		callout_reset(&sc->vtrnd_callout, 5 * hz, vtrnd_timer, sc);
	lwkt_serialize_exit(&sc->vtrnd_slz);
}

static void
vtrnd_intr(void *arg)
{
	struct vtrnd_softc *sc = arg;
	uint32_t len;

	lwkt_serialize_enter(&sc->vtrnd_slz);
	if (virtqueue_dequeue(sc->vtrnd_vq, &len) != NULL) {
		if (len > 0 && len <= sizeof(sc->vtrnd_value))
			add_buffer_randomness_src((const char *)&sc->vtrnd_value,
			    len, RAND_SRC_VIRTIO);
		virtqueue_enable_intr(sc->vtrnd_vq);
		callout_reset(&sc->vtrnd_callout, 5 * hz, vtrnd_timer, sc);
	}
	lwkt_serialize_exit(&sc->vtrnd_slz);
}
