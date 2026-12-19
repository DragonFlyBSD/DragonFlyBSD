/*
 * Copyright (c) 2026 Abdelkader Boudih <seuros@FreeBSD.org>
 * Copyright (c) 2008 Robert Nagy <robert@openbsd.org>
 * Copyright (c) 2008 Marcus Glocker <mglocker@openbsd.org>
 *
 * SPDX-License-Identifier: BSD-2-Clause AND ISC
 *
 * The cdev, kqfilter and buffer-pool handling are derived from uvideo(4).
 *
 * Ported from FreeBSD by Michael Neumann <mneumann@ntecs.de>
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/conf.h>
#include <sys/fcntl.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/proc.h>
#include <sys/event.h>
#include <sys/uio.h>
#include <sys/videoio.h>
#include <sys/device.h>
#include <sys/devfs.h>
#include <sys/libkern.h>

#include <vm/vm.h>
#include <vm/vm_extern.h>
#include <vm/vm_kern.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>
#include <vm/vm_map.h>

#include <dev/video/video/video_internal.h>

#include "video_if.h"

MALLOC_DEFINE(M_VIDEO, "video", "video(4) framework");

#define	VIDEO_UNIT_RETRIES	32

#define sx_xlock(l) lockmgr(l, LK_EXCLUSIVE)
#define sx_xunlock(l) lockmgr(l, LK_RELEASE)
#define sx_slock(l) lockmgr(l, LK_SHARED)
#define sx_sunlock(l) lockmgr(l, LK_RELEASE)

#define ASSERT_LOCKED(l) KKASSERT(lockstatus(l, curthread) == LK_EXCLUSIVE)

static struct unrhdr *video_unrhdr;

static d_open_t		video_open;
static d_close_t	video_close;
static d_read_t		video_read;
static d_ioctl_t	video_ioctl;
static d_kqfilter_t	video_kqfilter;
static d_mmap_single_t	video_mmap_single;

static struct dev_ops video_cdevsw = {
	{ "video", 0, D_MPSAFE },
	.d_open =	video_open,
	.d_close =	video_close,
	.d_read =	video_read,
	.d_ioctl =	video_ioctl,
	.d_kqfilter =	video_kqfilter,
	.d_mmap_single = video_mmap_single,
};

static struct video_buf_pool *
video_pool_alloc(u_int nbufs, size_t buf_size)
{
	struct video_buf_pool *pool;
	struct video_buf *vb;
	size_t map_size;
	vm_object_t obj;
	vm_offset_t kva;
	u_int i;
	int error;

	buf_size = round_page(buf_size);
	if (buf_size == 0 || nbufs == 0 || nbufs > VIDEO_MAX_BUFFERS)
		return (NULL);
	if (SIZE_MAX / nbufs < buf_size)
		return (NULL);
	map_size = (size_t)nbufs * buf_size;

	/*
	 * Use phys_pager_alloc() rather than a bare vm_object_allocate():
	 * the latter leaves un_pager.phys.ops NULL, which faults when the VM
	 * system calls phys_pager_getpages() from vm_map_wire() or from a
	 * userspace fault on the mapping.
	 */
	obj = phys_pager_alloc(NULL, map_size, VM_PROT_ALL, 0);
	if (obj == NULL)
		return (NULL);

	kva = vm_map_min(kernel_map);
        vm_object_hold(obj);
        vm_object_reference_locked(obj);
	error = vm_map_find(kernel_map, obj, NULL, 0, &kva, map_size,
	    PAGE_SIZE, 1, VM_MAPTYPE_NORMAL, VM_SUBSYS_VIDEO, 
	    VM_PROT_READ | VM_PROT_WRITE,
	    VM_PROT_READ | VM_PROT_WRITE, 0);
	vm_object_drop(obj);
	if (error != KERN_SUCCESS) {
		vm_object_deallocate(obj);
		return (NULL);
	}
#ifdef TODO 
	error = vm_map_wire(kernel_map, kva, kva + map_size,
	    VM_MAP_WIRE_SYSTEM | VM_MAP_WIRE_NOHOLES);
	if (error != KERN_SUCCESS) {
		vm_map_remove(kernel_map, kva, kva + map_size);
		return (NULL);
	}
#endif

	pool = kmalloc(sizeof(*pool), M_VIDEO, M_WAITOK | M_ZERO);
	pool->obj = obj;
	pool->kva = kva;
	pool->nbufs = nbufs;
	pool->buf_size = buf_size;
	pool->map_size = map_size;

	for (i = 0; i < nbufs; i++) {
		vb = &pool->bufs[i];
		vb->pool = pool;
		vb->index = i;
		vb->state = VB_IDLE;
		vb->length = buf_size;
		vb->buf = (uint8_t *)kva + (size_t)i * buf_size;
	}
	return (pool);
}

static void
video_pool_free(struct video_buf_pool *pool)
{

	/*
	 * Removing the kernel mapping drops the map's reference on the
	 * object.  Any surviving userspace mapping holds its own reference,
	 * so the frames stay alive until the last one goes away.
	 */
	vm_map_remove(kernel_map, pool->kva, pool->kva + pool->map_size);
	kfree(pool, M_VIDEO);
}

static void
video_pool_detach(struct video_device *vd)
{
	struct video_buf_pool *pool;

	mtx_lock(&vd->mtx);
	if (vd->owner != NULL) {
		vd->owner->read_buf = NULL;
		vd->owner->read_offset = 0;
	}
	while (vd->readers > 0)
		mtxsleep(&vd->readers, &vd->mtx, 0, "vdrain", 0);
	pool = vd->pool;
	vd->pool = NULL;
	STAILQ_INIT(&vd->queued);
	STAILQ_INIT(&vd->done);
	mtx_unlock(&vd->mtx);

	if (pool != NULL)
		video_pool_free(pool);
}

static void
video_stop(struct video_device *vd)
{
	u_int active = 0;

	ASSERT_LOCKED(&vd->cfg_sx);

	mtx_lock(&vd->mtx);
	vd->stopping = true;
	wakeup(&vd->done);
	mtx_unlock(&vd->mtx);

	VIDEO_STOP_STREAM(vd->dev);

	mtx_lock(&vd->mtx);
	if (vd->pool != NULL)
		for (u_int i = 0; i < vd->pool->nbufs; i++)
			if (vd->pool->bufs[i].state == VB_ACTIVE)
				active++;
	vd->streaming = false;
	vd->stopping = false;
	STAILQ_INIT(&vd->queued);
	STAILQ_INIT(&vd->done);
	mtx_unlock(&vd->mtx);

	if (active != 0)
		device_printf(vd->dev,
		    "stop_stream returned with %u buffer(s) still active\n",
		    active);
}

static void
video_file_dtor(void *arg)
{
	struct video_file *vf = arg;
	struct video_device *vd = vf->vd;

	sx_xlock(&vd->cfg_sx);

	if (vf->is_owner) {
		if (vd->streaming)
			video_stop(vd);

		video_pool_detach(vd);

		mtx_lock(&vd->mtx);
		vd->owner = NULL;
		mtx_unlock(&vd->mtx);
		vd->mode = VMODE_NONE;

		VIDEO_CLOSE(vd->dev);
	}

	sx_xunlock(&vd->cfg_sx);

	kfree(vf, M_VIDEO);
}

static int
video_open(struct dev_open_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct file *fp = ap->a_fpp ? *ap->a_fpp : NULL;
	struct video_device *vd = dev->si_drv1;
	struct video_file *vf;

	if (vd == NULL || vd->dying)
		return (ENXIO);

	vf = kmalloc(sizeof(*vf), M_VIDEO, M_WAITOK | M_ZERO);
	vf->vd = vd;

	return (devfs_set_cdevpriv(fp, vf, video_file_dtor));
}

static int
video_close(struct dev_close_args *ap __unused)
{

	return (0);
}

static int
video_claim_owner(struct video_device *vd, struct video_file *vf)
{
	int error;

	ASSERT_LOCKED(&vd->cfg_sx);

	if (vd->dying)
		return (ENXIO);
	if (vd->owner == vf)
		return (0);
	if (vd->owner != NULL)
		return (EBUSY);

	error = VIDEO_OPEN(vd->dev);
	if (error != 0)
		return (error);

	mtx_lock(&vd->mtx);
	vd->owner = vf;
	mtx_unlock(&vd->mtx);
	vf->is_owner = true;
	return (0);
}

struct video_buf *
video_buf_acquire(struct video_device *vd)
{
	struct video_buf *vb;

	mtx_lock(&vd->mtx);
	vb = vd->stopping ? NULL : STAILQ_FIRST(&vd->queued);
	if (vb != NULL) {
		STAILQ_REMOVE_HEAD(&vd->queued, entry);
		vb->state = VB_ACTIVE;
		vb->bytesused = 0;
	}
	mtx_unlock(&vd->mtx);
	return (vb);
}

void *
video_buf_data(struct video_buf *vb)
{

	return (vb->buf);
}

size_t
video_buf_size(struct video_buf *vb)
{

	return (vb->length);
}

u_int
video_buf_index(struct video_buf *vb)
{

	return (vb->index);
}

static int
video_buf_write(struct video_buf *vb, size_t offset, const void *src,
    size_t len)
{

	if (offset > vb->length || len > vb->length - offset)
		return (ENOSPC);

	memcpy((uint8_t *)vb->buf + offset, src, len);
	return (0);
}

void
video_buf_done(struct video_buf *vb, size_t bytesused, uint32_t sequence)
{
	struct video_device *vd;
	bool overrun;

	overrun = bytesused > vb->length;
	if (overrun)
		bytesused = 0;

	vd = vb->vd;
	mtx_lock(&vd->mtx);
	if (vb->state != VB_ACTIVE) {
		mtx_unlock(&vd->mtx);
		return;
	}
	vb->bytesused = bytesused;
	vb->sequence = sequence;
	getmicrouptime(&vb->timestamp);
	vb->flags = V4L2_BUF_FLAG_DONE | V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
	if (overrun)
		vb->flags |= V4L2_BUF_FLAG_ERROR;
	vb->state = VB_DONE;
	STAILQ_INSERT_TAIL(&vd->done, vb, entry);
	KNOTE(&vd->sel.ki_note, 0);
	wakeup(&vd->done);
	mtx_unlock(&vd->mtx);
}

void
video_buf_error(struct video_buf *vb)
{
	struct video_device *vd = vb->vd;

	mtx_lock(&vd->mtx);
	if (vb->state != VB_ACTIVE) {
		mtx_unlock(&vd->mtx);
		return;
	}
	vb->bytesused = 0;
	vb->flags = V4L2_BUF_FLAG_ERROR;
	getmicrouptime(&vb->timestamp);
	vb->state = VB_ERROR;
	STAILQ_INSERT_TAIL(&vd->done, vb, entry);
	KNOTE(&vd->sel.ki_note, 0);
	wakeup(&vd->done);
	mtx_unlock(&vd->mtx);
}

void
video_frame_drop(struct video_device *vd)
{
	struct video_buf *vb;

	if ((vb = video_buf_acquire(vd)) != NULL)
		video_buf_error(vb);
}

int
video_frame_put(struct video_device *vd, const void *src, size_t len,
    uint32_t sequence)
{
	struct video_buf *vb;

	if (len == 0) {
		video_frame_drop(vd);
		return (EINVAL);
	}
	if ((vb = video_buf_acquire(vd)) == NULL)
		return (ENOBUFS);
	if (video_buf_write(vb, 0, src, len) != 0) {
		video_buf_error(vb);
		return (ENOSPC);
	}
	video_buf_done(vb, len, sequence);
	return (0);
}

int
video_mode_format(device_t dev, uint32_t index, struct video_format *f)
{
	struct video_format m, p;
	uint32_t n = 0;
	int error;

	for (uint32_t i = 0; (error = VIDEO_ENUM_MODE(dev, i, &m)) == 0;
	    i++) {
		bool seen = false;

		for (uint32_t j = 0; j < i && !seen; j++)
			seen = VIDEO_ENUM_MODE(dev, j, &p) == 0 &&
			    p.pixelformat == m.pixelformat;
		if (seen)
			continue;
		if (n++ == index) {
			*f = m;
			return (0);
		}
	}
	return (error == ENOTTY && index == 0 ? ENOTTY : EINVAL);
}

int
video_mode_framesize(device_t dev, struct video_frmsizeenum *fs)
{
	struct video_format m;
	uint32_t n = 0;
	int error;

	for (uint32_t i = 0; (error = VIDEO_ENUM_MODE(dev, i, &m)) == 0;
	    i++) {
		if (m.pixelformat != fs->pixelformat)
			continue;
		if (n++ == fs->index) {
			fs->type = V4L2_FRMSIZE_TYPE_DISCRETE;
			fs->discrete.width = m.width;
			fs->discrete.height = m.height;
			return (0);
		}
	}
	return (error == ENOTTY && fs->index == 0 ? ENOTTY : EINVAL);
}

int
video_mode_find(device_t dev, struct video_format *f, uint32_t *mode)
{
	struct video_format m, best = { 0 };
	uint32_t pixfmt = f->pixelformat, besti = 0;
	bool have = false, fits = false, any = false;
	int error;

	for (uint32_t i = 0; VIDEO_ENUM_MODE(dev, i, &m) == 0; i++)
		if (m.pixelformat == pixfmt)
			any = true;
	if (!any) {
		if ((error = VIDEO_ENUM_MODE(dev, 0, &m)) != 0)
			return (error);
		pixfmt = m.pixelformat;
	}
	for (uint32_t i = 0; VIDEO_ENUM_MODE(dev, i, &m) == 0; i++) {
		bool mfits;
		uint64_t area, barea;

		if (m.pixelformat != pixfmt)
			continue;
		mfits = m.width <= f->width && m.height <= f->height;
		area = (uint64_t)m.width * m.height;
		barea = (uint64_t)best.width * best.height;
		if (!have || (mfits && !fits) ||
		    (mfits == fits && (fits ? area > barea : area < barea))) {
			best = m;
			besti = i;
			fits = mfits;
			have = true;
		}
	}
	*f = best;
	if (mode != NULL)
		*mode = besti;
	return (0);
}

static int
video_querycap(struct video_device *vd, struct v4l2_capability *cap)
{
	struct video_caps vc;
	int error;

	memset(&vc, 0, sizeof(vc));
	error = VIDEO_QUERYCAP(vd->dev, &vc);
	if (error != 0)
		return (error);

	memset(cap, 0, sizeof(*cap));
	strlcpy((char *)cap->driver, vc.driver, sizeof(cap->driver));
	strlcpy((char *)cap->card, vc.card, sizeof(cap->card));
	strlcpy((char *)cap->bus_info, vc.bus_info, sizeof(cap->bus_info));
	cap->version = vc.version;
	cap->device_caps = vc.capabilities | V4L2_CAP_EXT_PIX_FORMAT;
	cap->capabilities = vc.capabilities | V4L2_CAP_DEVICE_CAPS |
	    V4L2_CAP_EXT_PIX_FORMAT;
	return (0);
}

static const struct {
	uint32_t	fourcc;
	const char	*name;
} video_fourcc_names[] = {
	{ V4L2_PIX_FMT_YUYV,	"YUYV 4:2:2" },
	{ V4L2_PIX_FMT_UYVY,	"UYVY 4:2:2" },
	{ V4L2_PIX_FMT_YVYU,	"YVYU 4:2:2" },
	{ V4L2_PIX_FMT_Y41P,	"YUV 4:1:1 (Packed)" },
	{ V4L2_PIX_FMT_NV12,	"Y/UV 4:2:0" },
	{ V4L2_PIX_FMT_NV21,	"Y/VU 4:2:0" },
	{ V4L2_PIX_FMT_M420,	"YUV 4:2:0 (M420)" },
	{ V4L2_PIX_FMT_YUV420,	"Planar YUV 4:2:0" },
	{ V4L2_PIX_FMT_YVU420,	"Planar YVU 4:2:0" },
	{ V4L2_PIX_FMT_GREY,	"8-bit Greyscale" },
	{ V4L2_PIX_FMT_Y10,	"10-bit Greyscale" },
	{ V4L2_PIX_FMT_Y12,	"12-bit Greyscale" },
	{ V4L2_PIX_FMT_Y16,	"16-bit Greyscale" },
	{ V4L2_PIX_FMT_Z16,	"16-bit Depth" },
	{ V4L2_PIX_FMT_RGB565,	"16-bit RGB 5-6-5" },
	{ V4L2_PIX_FMT_RGB24,	"24-bit RGB 8-8-8" },
	{ V4L2_PIX_FMT_BGR24,	"24-bit BGR 8-8-8" },
	{ V4L2_PIX_FMT_MJPEG,	"Motion-JPEG" },
	{ V4L2_PIX_FMT_H264,	"H.264" },
	{ V4L2_PIX_FMT_HEVC,	"HEVC" },
};

static void
video_fourcc_name(uint32_t fourcc, char *buf, size_t len)
{

	for (u_int i = 0; i < nitems(video_fourcc_names); i++) {
		if (video_fourcc_names[i].fourcc == fourcc) {
			strlcpy(buf, video_fourcc_names[i].name, len);
			return;
		}
	}
	ksnprintf(buf, len, "%c%c%c%c", fourcc & 0x7f, (fourcc >> 8) & 0x7f,
	    (fourcc >> 16) & 0x7f, (fourcc >> 24) & 0x7f);
}

static int
video_enum_fmt(struct video_device *vd, struct v4l2_fmtdesc *fd)
{
	struct video_format vf;
	int error;

	if (fd->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	memset(&vf, 0, sizeof(vf));
	error = VIDEO_ENUM_FORMAT(vd->dev, fd->index, &vf);
	if (error != 0)
		return (error);

	fd->pixelformat = vf.pixelformat;
	fd->flags = vf.flags;
	if (vf.description[0] != '\0')
		strlcpy((char *)fd->description, vf.description,
		    sizeof(fd->description));
	else
		video_fourcc_name(vf.pixelformat, (char *)fd->description,
		    sizeof(fd->description));
	return (0);
}

static int
video_g_fmt(struct video_device *vd, struct v4l2_format *f)
{
	struct video_format vf;
	int error;

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	memset(&vf, 0, sizeof(vf));
	error = VIDEO_GET_FORMAT(vd->dev, &vf);
	if (error != 0)
		return (error);

	memset(&f->fmt.pix, 0, sizeof(f->fmt.pix));
	f->fmt.pix.width = vf.width;
	f->fmt.pix.height = vf.height;
	f->fmt.pix.pixelformat = vf.pixelformat;
	f->fmt.pix.field = vf.field;
	f->fmt.pix.bytesperline = vf.bytesperline;
	f->fmt.pix.sizeimage = vf.sizeimage;
	f->fmt.pix.colorspace = vf.colorspace;
	f->fmt.pix.xfer_func = vf.xfer_func;
	f->fmt.pix.ycbcr_enc = vf.ycbcr_enc;
	f->fmt.pix.flags = vf.flags;
	return (0);
}

static int
video_s_fmt(struct video_device *vd, struct video_file *vf,
    struct v4l2_format *f)
{
	struct video_format fmt;
	int error;

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	sx_xlock(&vd->cfg_sx);
	error = video_claim_owner(vd, vf);
	if (error != 0) {
		sx_xunlock(&vd->cfg_sx);
		return (error);
	}
	if (vd->streaming) {
		sx_xunlock(&vd->cfg_sx);
		return (EBUSY);
	}

	memset(&fmt, 0, sizeof(fmt));
	fmt.width = f->fmt.pix.width;
	fmt.height = f->fmt.pix.height;
	fmt.pixelformat = f->fmt.pix.pixelformat;
	fmt.field = f->fmt.pix.field;

	error = VIDEO_SET_FORMAT(vd->dev, &fmt);
	if (error == 0) {
		VIDEO_GET_FORMAT(vd->dev, &vd->format);

		f->fmt.pix.width = vd->format.width;
		f->fmt.pix.height = vd->format.height;
		f->fmt.pix.pixelformat = vd->format.pixelformat;
		f->fmt.pix.field = vd->format.field;
		f->fmt.pix.bytesperline = vd->format.bytesperline;
		f->fmt.pix.sizeimage = vd->format.sizeimage;
		f->fmt.pix.colorspace = vd->format.colorspace;
	}
	sx_xunlock(&vd->cfg_sx);
	return (error);
}

static int
video_try_fmt(struct video_device *vd, struct v4l2_format *f)
{
	struct video_format fmt;
	int error;

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	memset(&fmt, 0, sizeof(fmt));
	fmt.width = f->fmt.pix.width;
	fmt.height = f->fmt.pix.height;
	fmt.pixelformat = f->fmt.pix.pixelformat;
	fmt.field = f->fmt.pix.field;

	error = VIDEO_TRY_FORMAT(vd->dev, &fmt);
	if (error == 0) {
		f->fmt.pix.width = fmt.width;
		f->fmt.pix.height = fmt.height;
		f->fmt.pix.pixelformat = fmt.pixelformat;
		f->fmt.pix.field = fmt.field;
		f->fmt.pix.bytesperline = fmt.bytesperline;
		f->fmt.pix.sizeimage = fmt.sizeimage;
		f->fmt.pix.colorspace = fmt.colorspace;
	}
	return (error);
}

static int
video_reqbufs(struct video_device *vd, struct video_file *vf,
    struct v4l2_requestbuffers *rb)
{
	struct video_buf_pool *pool;
	int error;

	if (rb->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	if (rb->memory != V4L2_MEMORY_MMAP)
		return (EINVAL);

	sx_xlock(&vd->cfg_sx);
	error = video_claim_owner(vd, vf);
	if (error != 0) {
		sx_xunlock(&vd->cfg_sx);
		return (error);
	}
	if (vd->streaming) {
		sx_xunlock(&vd->cfg_sx);
		return (EBUSY);
	}

	video_pool_detach(vd);

	if (rb->count == 0) {
		vd->mode = VMODE_NONE;
		sx_xunlock(&vd->cfg_sx);
		rb->capabilities = V4L2_BUF_CAP_SUPPORTS_MMAP;
		return (0);
	}

	if (rb->count > VIDEO_MAX_BUFFERS)
		rb->count = VIDEO_MAX_BUFFERS;
	if (rb->count < 2)
		rb->count = 2;

	if (vd->format.sizeimage == 0) {
		error = VIDEO_GET_FORMAT(vd->dev, &vd->format);
		if (error != 0 || vd->format.sizeimage == 0) {
			sx_xunlock(&vd->cfg_sx);
			return (error != 0 ? error : EINVAL);
		}
	}

	pool = video_pool_alloc(rb->count, vd->format.sizeimage);
	if (pool == NULL) {
		sx_xunlock(&vd->cfg_sx);
		return (ENOMEM);
	}
	mtx_lock(&vd->mtx);
	vd->pool = pool;
	mtx_unlock(&vd->mtx);

	vd->mode = VMODE_MMAP;
	rb->capabilities = V4L2_BUF_CAP_SUPPORTS_MMAP;
	sx_xunlock(&vd->cfg_sx);
	return (0);
}

static int
video_querybuf(struct video_device *vd, struct video_file *vf,
    struct v4l2_buffer *b)
{
	struct video_buf *vb;

	if (b->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	mtx_lock(&vd->mtx);
	if (vd->owner != vf) {
		mtx_unlock(&vd->mtx);
		return (EPERM);
	}
	if (vd->pool == NULL || b->index >= vd->pool->nbufs) {
		mtx_unlock(&vd->mtx);
		return (EINVAL);
	}

	vb = &vd->pool->bufs[b->index];
	b->memory = V4L2_MEMORY_MMAP;
	b->length = vb->length;
	b->m.offset = vb->index * vd->pool->buf_size;
	b->bytesused = vb->bytesused;
	b->field = V4L2_FIELD_NONE;
	b->timestamp = vb->timestamp;
	b->sequence = vb->sequence;
	b->flags = 0;

	switch (vb->state) {
	case VB_QUEUED:
	case VB_ACTIVE:
		b->flags |= V4L2_BUF_FLAG_QUEUED;
		break;
	case VB_DONE:
		b->flags |= V4L2_BUF_FLAG_DONE;
		break;
	case VB_ERROR:
		b->flags |= V4L2_BUF_FLAG_DONE | V4L2_BUF_FLAG_ERROR;
		break;
	default:
		break;
	}
	b->flags |= V4L2_BUF_FLAG_MAPPED | V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
	mtx_unlock(&vd->mtx);
	return (0);
}

static int
video_qbuf(struct video_device *vd, struct video_file *vf,
    struct v4l2_buffer *b)
{
	struct video_buf *vb;

	if (b->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	if (b->memory != V4L2_MEMORY_MMAP)
		return (EINVAL);

	mtx_lock(&vd->mtx);
	if (vd->owner != vf) {
		mtx_unlock(&vd->mtx);
		return (EPERM);
	}
	if (vd->pool == NULL || vd->mode != VMODE_MMAP ||
	    b->index >= vd->pool->nbufs) {
		mtx_unlock(&vd->mtx);
		return (EINVAL);
	}

	vb = &vd->pool->bufs[b->index];
	if (vb->state != VB_IDLE) {
		mtx_unlock(&vd->mtx);
		return (EINVAL);
	}

	vb->state = VB_QUEUED;
	vb->bytesused = 0;
	vb->vd = vd;
	STAILQ_INSERT_TAIL(&vd->queued, vb, entry);
	if (vd->streaming)
		VIDEO_BUF_QUEUED(vd->dev);
	mtx_unlock(&vd->mtx);

	b->flags = V4L2_BUF_FLAG_QUEUED | V4L2_BUF_FLAG_MAPPED;
	return (0);
}

static int
video_dqbuf(struct video_device *vd, struct video_file *vf,
    struct v4l2_buffer *b, int flags)
{
	struct video_buf *vb;
	int error;

	if (b->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	if (b->memory != V4L2_MEMORY_MMAP)
		return (EINVAL);

	mtx_lock(&vd->mtx);
	if (vd->owner != vf) {
		mtx_unlock(&vd->mtx);
		return (EPERM);
	}
	while (STAILQ_EMPTY(&vd->done)) {
		if (!vd->streaming || vd->stopping) {
			mtx_unlock(&vd->mtx);
			return (EINVAL);
		}
		if (flags & O_NONBLOCK) {
			mtx_unlock(&vd->mtx);
			return (EAGAIN);
		}
		error = mtxsleep(&vd->done, &vd->mtx, PCATCH, "vdqbuf", 0);
		if (error != 0) {
			mtx_unlock(&vd->mtx);
			return (error);
		}
	}

	vb = STAILQ_FIRST(&vd->done);
	STAILQ_REMOVE_HEAD(&vd->done, entry);

	b->index = vb->index;
	b->bytesused = vb->bytesused;
	b->field = V4L2_FIELD_NONE;
	b->timestamp = vb->timestamp;
	b->sequence = vb->sequence;
	b->memory = V4L2_MEMORY_MMAP;
	b->m.offset = vb->index * vd->pool->buf_size;
	b->length = vb->length;
	b->flags = V4L2_BUF_FLAG_MAPPED | V4L2_BUF_FLAG_DONE |
	    V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
	if (vb->flags & V4L2_BUF_FLAG_ERROR)
		b->flags |= V4L2_BUF_FLAG_ERROR;

	vb->state = VB_IDLE;
	mtx_unlock(&vd->mtx);

	return (0);
}

static int
video_streamon(struct video_device *vd, struct video_file *vf, int *type)
{
	int error;

	if (*type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	sx_xlock(&vd->cfg_sx);
	error = video_claim_owner(vd, vf);
	if (error != 0) {
		sx_xunlock(&vd->cfg_sx);
		return (error);
	}
	if (vd->streaming) {
		sx_xunlock(&vd->cfg_sx);
		return (0);
	}
	if (vd->pool == NULL || vd->mode != VMODE_MMAP) {
		sx_xunlock(&vd->cfg_sx);
		return (EINVAL);
	}

	error = VIDEO_START_STREAM(vd->dev);
	if (error != 0) {
		sx_xunlock(&vd->cfg_sx);
		return (error);
	}

	mtx_lock(&vd->mtx);
	vd->streaming = true;
	mtx_unlock(&vd->mtx);

	sx_xunlock(&vd->cfg_sx);
	return (0);
}

static int
video_streamoff(struct video_device *vd, struct video_file *vf, int *type)
{
	struct video_buf *vb;

	if (*type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);

	sx_xlock(&vd->cfg_sx);
	if (vd->owner != vf) {
		sx_xunlock(&vd->cfg_sx);
		return (EBUSY);
	}
	if (!vd->streaming) {
		sx_xunlock(&vd->cfg_sx);
		return (0);
	}

	video_stop(vd);

	mtx_lock(&vd->mtx);
	for (u_int i = 0; i < vd->pool->nbufs; i++) {
		vb = &vd->pool->bufs[i];
		vb->state = VB_IDLE;
		vb->bytesused = 0;
		vb->vd = NULL;
	}
	vf->read_buf = NULL;
	vf->read_offset = 0;
	mtx_unlock(&vd->mtx);

	sx_xunlock(&vd->cfg_sx);
	return (0);
}

static uint64_t
video_fract_100ns(const struct video_fract *f)
{

	return (f->denominator == 0 ? 0 :
	    (uint64_t)f->numerator * 10000000 / f->denominator);
}

static bool
video_snap_interval(struct video_device *vd, struct video_fract *want)
{
	struct video_frmivalenum fi;
	struct video_format fmt;
	struct video_fract best = *want;
	uint64_t t = video_fract_100ns(want), bestd = UINT64_MAX, d, lo, hi;
	uint32_t n = 0;

	memset(&fmt, 0, sizeof(fmt));
	if (VIDEO_GET_FORMAT(vd->dev, &fmt) != 0)
		return (false);
	for (;; n++) {
		memset(&fi, 0, sizeof(fi));
		fi.index = n;
		fi.pixelformat = fmt.pixelformat;
		fi.width = fmt.width;
		fi.height = fmt.height;
		if (VIDEO_ENUM_FRAMEINTERVALS(vd->dev, &fi) != 0)
			break;
		if (fi.type != V4L2_FRMIVAL_TYPE_DISCRETE) {
			lo = video_fract_100ns(&fi.stepwise.min);
			hi = video_fract_100ns(&fi.stepwise.max);
			want->numerator = (uint32_t)MAX(lo, MIN(t, hi));
			want->denominator = 10000000;
			return (true);
		}
		d = video_fract_100ns(&fi.discrete);
		d = d > t ? d - t : t - d;
		if (d < bestd) {
			bestd = d;
			best = fi.discrete;
		}
	}
	if (n > 0)
		*want = best;
	return (n > 1);
}

static int
video_g_parm(struct video_device *vd, struct v4l2_streamparm *sp)
{
	struct video_fract fract = { 0, 0 };
	bool choice;
	int error;

	if (sp->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	error = VIDEO_GET_PARM(vd->dev, &fract);
	choice = video_snap_interval(vd, &fract);
	if (error != 0 && error != ENOTTY)
		return (error);
	if (fract.denominator == 0)
		return (ENOTTY);

	memset(&sp->parm.capture, 0, sizeof(sp->parm.capture));
	sp->parm.capture.capability = choice ? V4L2_CAP_TIMEPERFRAME : 0;
	sp->parm.capture.timeperframe.numerator = fract.numerator;
	sp->parm.capture.timeperframe.denominator = fract.denominator;
	return (0);
}

static int
video_s_parm(struct video_device *vd, struct v4l2_streamparm *sp)
{
	struct video_fract fract;
	int error;

	if (sp->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return (EINVAL);
	fract.numerator = sp->parm.capture.timeperframe.numerator;
	fract.denominator = sp->parm.capture.timeperframe.denominator;
	if (fract.numerator == 0 || fract.denominator == 0)
		return (video_g_parm(vd, sp));

	(void)video_snap_interval(vd, &fract);
	error = VIDEO_SET_PARM(vd->dev, &fract);
	if (error == ENOTTY)
		return (video_g_parm(vd, sp));
	if (error != 0)
		return (error);
	return (video_g_parm(vd, sp));
}

static int
video_queryctrl(struct video_device *vd, struct v4l2_queryctrl *qc)
{
	static const uint32_t ranges[][2] = {
		{ V4L2_CID_BASE, V4L2_CID_LASTP1 },
		{ V4L2_CID_CAMERA_CLASS_BASE, V4L2_CID_CAMERA_CLASS_BASE + 64 },
		{ V4L2_CID_PRIVATE_BASE, V4L2_CID_PRIVATE_BASE + 64 },
	};
	struct video_control_desc desc;
	uint32_t start;
	int error = EINVAL;

	memset(&desc, 0, sizeof(desc));
	if ((qc->id & V4L2_CTRL_FLAG_NEXT_CTRL) == 0) {
		desc.id = qc->id;
		error = VIDEO_QUERY_CONTROL(vd->dev, &desc);
	} else {
		start = (qc->id & V4L2_CTRL_ID_MASK) + 1;
		for (u_int r = 0; r < nitems(ranges) && error != 0; r++) {
			for (uint32_t id = MAX(start, ranges[r][0]);
			    id < ranges[r][1]; id++) {
				memset(&desc, 0, sizeof(desc));
				desc.id = id;
				error = VIDEO_QUERY_CONTROL(vd->dev, &desc);
				if (error == 0)
					break;
			}
		}
	}
	if (error != 0)
		return (error);

	qc->id = desc.id;
	qc->type = desc.type;
	strlcpy((char *)qc->name, desc.name, sizeof(qc->name));
	qc->minimum = desc.minimum;
	qc->maximum = desc.maximum;
	qc->step = desc.step;
	qc->default_value = desc.default_value;
	qc->flags = desc.flags;
	return (0);
}

static int
video_g_ctrl(struct video_device *vd, struct v4l2_control *c)
{
	struct video_control vc;
	int error;

	vc.id = c->id;
	vc.value = 0;
	error = VIDEO_GET_CONTROL(vd->dev, &vc);
	if (error == 0)
		c->value = vc.value;
	return (error);
}

static int
video_s_ctrl(struct video_device *vd, struct v4l2_control *c)
{
	struct video_control vc;

	vc.id = c->id;
	vc.value = c->value;
	return (VIDEO_SET_CONTROL(vd->dev, &vc));
}

static int
video_enum_framesizes(struct video_device *vd, struct v4l2_frmsizeenum *fs)
{
	struct video_frmsizeenum vfs;
	int error;

	memset(&vfs, 0, sizeof(vfs));
	vfs.index = fs->index;
	vfs.pixelformat = fs->pixel_format;
	error = VIDEO_ENUM_FRAMESIZES(vd->dev, &vfs);
	if (error != 0)
		return (error);

	fs->type = vfs.type;
	if (vfs.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
		fs->discrete.width = vfs.discrete.width;
		fs->discrete.height = vfs.discrete.height;
	} else {
		fs->stepwise.min_width = vfs.stepwise.min_width;
		fs->stepwise.max_width = vfs.stepwise.max_width;
		fs->stepwise.step_width = vfs.stepwise.step_width;
		fs->stepwise.min_height = vfs.stepwise.min_height;
		fs->stepwise.max_height = vfs.stepwise.max_height;
		fs->stepwise.step_height = vfs.stepwise.step_height;
	}
	return (0);
}

static int
video_enum_frameintervals(struct video_device *vd,
    struct v4l2_frmivalenum *fi)
{
	struct video_frmivalenum vfi;
	int error;

	memset(&vfi, 0, sizeof(vfi));
	vfi.index = fi->index;
	vfi.pixelformat = fi->pixel_format;
	vfi.width = fi->width;
	vfi.height = fi->height;
	error = VIDEO_ENUM_FRAMEINTERVALS(vd->dev, &vfi);
	if (error == ENOTTY && vfi.index == 0 &&
	    VIDEO_GET_PARM(vd->dev, &vfi.discrete) == 0) {
		vfi.type = V4L2_FRMIVAL_TYPE_DISCRETE;
		error = 0;
	}
	if (error != 0)
		return (error);

	fi->type = vfi.type;
	if (vfi.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
		fi->discrete.numerator = vfi.discrete.numerator;
		fi->discrete.denominator = vfi.discrete.denominator;
	} else {
		fi->stepwise.min.numerator = vfi.stepwise.min.numerator;
		fi->stepwise.min.denominator = vfi.stepwise.min.denominator;
		fi->stepwise.max.numerator = vfi.stepwise.max.numerator;
		fi->stepwise.max.denominator = vfi.stepwise.max.denominator;
		fi->stepwise.step.numerator = vfi.stepwise.step.numerator;
		fi->stepwise.step.denominator = vfi.stepwise.step.denominator;
	}
	return (0);
}

static int
video_enum_input(struct video_device *vd, struct v4l2_input *inp)
{
	struct video_input vi;
	int error;

	memset(&vi, 0, sizeof(vi));
	error = VIDEO_ENUM_INPUT(vd->dev, inp->index, &vi);
	if (error != 0)
		return (error);

	strlcpy((char *)inp->name, vi.name, sizeof(inp->name));
	inp->type = vi.type;
	return (0);
}

static int
video_g_input(struct video_device *vd, int *index)
{
	uint32_t idx;
	int error;

	error = VIDEO_GET_INPUT(vd->dev, &idx);
	if (error == 0)
		*index = idx;
	return (error);
}

static int
video_s_input(struct video_device *vd, int *index)
{

	return (VIDEO_SET_INPUT(vd->dev, *index));
}

static int
video_ioctl(struct dev_ioctl_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	u_long cmd = ap->a_cmd;
	caddr_t data = ap->a_data;
	int fflag = ap->a_fflag;
	struct video_device *vd = dev->si_drv1;
	struct video_file *vf;
	int error;

	if (vd == NULL || vd->dying)
		return (ENXIO);

	error = devfs_get_cdevpriv(ap->a_fp, (void **)&vf);
	if (error != 0)
		return (error);

	switch (cmd) {
	case VIDIOC_QUERYCAP:
		return (video_querycap(vd, (struct v4l2_capability *)data));
	case VIDIOC_ENUM_FMT:
		return (video_enum_fmt(vd, (struct v4l2_fmtdesc *)data));
	case VIDIOC_G_FMT:
		return (video_g_fmt(vd, (struct v4l2_format *)data));
	case VIDIOC_S_FMT:
		return (video_s_fmt(vd, vf, (struct v4l2_format *)data));
	case VIDIOC_TRY_FMT:
		return (video_try_fmt(vd, (struct v4l2_format *)data));
	case VIDIOC_REQBUFS:
		return (video_reqbufs(vd, vf,
		    (struct v4l2_requestbuffers *)data));
	case VIDIOC_QUERYBUF:
		return (video_querybuf(vd, vf, (struct v4l2_buffer *)data));
	case VIDIOC_QBUF:
		return (video_qbuf(vd, vf, (struct v4l2_buffer *)data));
	case VIDIOC_DQBUF:
		return (video_dqbuf(vd, vf, (struct v4l2_buffer *)data,
		    fflag));
	case VIDIOC_STREAMON:
		return (video_streamon(vd, vf, (int *)data));
	case VIDIOC_STREAMOFF:
		return (video_streamoff(vd, vf, (int *)data));
	case VIDIOC_G_PARM:
		return (video_g_parm(vd, (struct v4l2_streamparm *)data));
	case VIDIOC_S_PARM:
		return (video_s_parm(vd, (struct v4l2_streamparm *)data));
	case VIDIOC_QUERYCTRL:
		return (video_queryctrl(vd, (struct v4l2_queryctrl *)data));
	case VIDIOC_G_CTRL:
		return (video_g_ctrl(vd, (struct v4l2_control *)data));
	case VIDIOC_S_CTRL:
		return (video_s_ctrl(vd, (struct v4l2_control *)data));
	case VIDIOC_ENUMINPUT:
		return (video_enum_input(vd, (struct v4l2_input *)data));
	case VIDIOC_G_INPUT:
		return (video_g_input(vd, (int *)data));
	case VIDIOC_S_INPUT:
		return (video_s_input(vd, (int *)data));
	case VIDIOC_ENUM_FRAMESIZES:
		return (video_enum_framesizes(vd,
		    (struct v4l2_frmsizeenum *)data));
	case VIDIOC_ENUM_FRAMEINTERVALS:
		return (video_enum_frameintervals(vd,
		    (struct v4l2_frmivalenum *)data));
	default:
		return (ENOTTY);
	}
}

static int
video_read(struct dev_read_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct uio *uio = ap->a_uio;
	int ioflag = ap->a_ioflag;
	struct video_device *vd = dev->si_drv1;
	struct video_buf_pool *pool;
	struct video_file *vf;
	struct video_buf *vb;
	uint8_t *src;
	size_t bytesused, chunk, offset;
	int error;

	if (vd == NULL || vd->dying)
		return (ENXIO);

	error = devfs_get_cdevpriv(ap->a_fp, (void **)&vf);
	if (error != 0)
		return (error);

	mtx_lock(&vd->mtx);
	while (vf->reading) {
		error = mtxsleep(&vf->reading, &vd->mtx, PCATCH, "vrdser", 0);
		if (error != 0) {
			mtx_unlock(&vd->mtx);
			return (error);
		}
	}
	vf->reading = true;
	mtx_unlock(&vd->mtx);

	sx_xlock(&vd->cfg_sx);
	error = video_claim_owner(vd, vf);
	if (error != 0) {
		sx_xunlock(&vd->cfg_sx);
		goto out;
	}

	if (!vd->streaming) {
		if (vd->mode == VMODE_MMAP) {
			sx_xunlock(&vd->cfg_sx);
			error = EBUSY;
			goto out;
		}

		if (vd->format.sizeimage == 0) {
			error = VIDEO_GET_FORMAT(vd->dev, &vd->format);
			if (error != 0 || vd->format.sizeimage == 0) {
				sx_xunlock(&vd->cfg_sx);
				if (error == 0)
					error = EIO;
				goto out;
			}
		}

		if (vd->pool == NULL) {
			pool = video_pool_alloc(VIDEO_READ_BUFFERS,
			    vd->format.sizeimage);
			if (pool == NULL) {
				sx_xunlock(&vd->cfg_sx);
				error = ENOMEM;
				goto out;
			}
			mtx_lock(&vd->mtx);
			vd->pool = pool;
			mtx_unlock(&vd->mtx);
		}
		vd->mode = VMODE_READ;

		mtx_lock(&vd->mtx);
		for (u_int i = 0; i < vd->pool->nbufs; i++) {
			vb = &vd->pool->bufs[i];
			vb->state = VB_QUEUED;
			vb->vd = vd;
			STAILQ_INSERT_TAIL(&vd->queued, vb, entry);
		}
		mtx_unlock(&vd->mtx);

		error = VIDEO_START_STREAM(vd->dev);
		if (error != 0) {
			video_pool_detach(vd);
			vd->mode = VMODE_NONE;
			sx_xunlock(&vd->cfg_sx);
			goto out;
		}

		mtx_lock(&vd->mtx);
		vd->streaming = true;
		mtx_unlock(&vd->mtx);
	}
	sx_xunlock(&vd->cfg_sx);

	mtx_lock(&vd->mtx);
	while (vf->read_buf == NULL) {
		if ((vb = STAILQ_FIRST(&vd->done)) != NULL) {
			STAILQ_REMOVE_HEAD(&vd->done, entry);
			if (vb->state == VB_ERROR || vb->bytesused == 0) {
				vb->state = VB_QUEUED;
				vb->bytesused = 0;
				STAILQ_INSERT_TAIL(&vd->queued, vb, entry);
				VIDEO_BUF_QUEUED(vd->dev);
				continue;
			}
			vf->read_buf = vb;
			vf->read_offset = 0;
			break;
		}
		if (!vd->streaming || vd->stopping) {
			mtx_unlock(&vd->mtx);
			error = EIO;
			goto out;
		}
		if (ioflag & O_NONBLOCK) {
			mtx_unlock(&vd->mtx);
			error = EAGAIN;
			goto out;
		}
		error = mtxsleep(&vd->done, &vd->mtx, PCATCH, "vread", 0);
		if (error != 0) {
			mtx_unlock(&vd->mtx);
			goto out;
		}
	}

	vb = vf->read_buf;
	bytesused = vb->bytesused;
	offset = vf->read_offset;
	chunk = 0;
	if (uio->uio_resid > 0 && offset < bytesused) {
		chunk = MIN((size_t)uio->uio_resid, bytesused - offset);
		src = (uint8_t *)vb->buf + offset;
		vd->readers++;
		mtx_unlock(&vd->mtx);

		error = uiomove(src, chunk, uio);

		mtx_lock(&vd->mtx);
		if (--vd->readers == 0)
			wakeup(&vd->readers);
		if (error != 0) {
			mtx_unlock(&vd->mtx);
			goto out;
		}
	}

	if (vf->read_buf == vb) {
		vf->read_offset = offset + chunk;
		if (vf->read_offset >= bytesused) {
			vf->read_buf = NULL;
			vf->read_offset = 0;
			vb->state = VB_QUEUED;
			vb->bytesused = 0;
			STAILQ_INSERT_TAIL(&vd->queued, vb, entry);
			VIDEO_BUF_QUEUED(vd->dev);
		}
	}
	mtx_unlock(&vd->mtx);

	error = 0;
out:
	mtx_lock(&vd->mtx);
	vf->reading = false;
	wakeup(&vf->reading);
	mtx_unlock(&vd->mtx);
	return (error);
}

#ifdef __FreeBSD__
static int
video_poll(struct cdev *dev, int events, struct thread *td)
{
	struct video_device *vd = dev->si_drv1;
	int revents = 0;

	if (vd == NULL || vd->dying)
		return (POLLHUP);

	mtx_lock(&vd->mtx);
	if (events & (POLLIN | POLLRDNORM)) {
		if (!STAILQ_EMPTY(&vd->done))
			revents |= events & (POLLIN | POLLRDNORM);
		else
			selrecord(td, &vd->sel);
	}
	mtx_unlock(&vd->mtx);
	return (revents);
}
#endif

static void video_kqfilter_detach(struct knote *kn);
static int video_kqfilter_event(struct knote *kn, long hint);

static const struct filterops video_read_filterops = {
	.f_flags =	FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_detach =	video_kqfilter_detach,
	.f_event =	video_kqfilter_event,
};

static void
video_kqfilter_detach(struct knote *kn)
{
	struct video_device *vd = (struct video_device *)kn->kn_hook;

	mtx_lock(&vd->mtx);
	knote_remove(&vd->sel.ki_note, kn);
	mtx_unlock(&vd->mtx);
}

static int
video_kqfilter_event(struct knote *kn, long hint)
{
	struct video_device *vd = (struct video_device *)kn->kn_hook;

	if (!STAILQ_EMPTY(&vd->done)) {
		kn->kn_data = 1;
		return (1);
	}
	return (0);
}

static int
video_kqfilter(struct dev_kqfilter_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	struct knote *kn = ap->a_kn;
	struct video_device *vd = dev->si_drv1;

	if (vd == NULL || vd->dying)
		return (ENXIO);

	switch (kn->kn_filter) {
	case EVFILT_READ:
		kn->kn_fop = __DECONST(struct filterops*, &video_read_filterops);
		kn->kn_hook = (caddr_t)vd;
		mtx_lock(&vd->mtx);
		knote_insert(&vd->sel.ki_note, kn);
		mtx_unlock(&vd->mtx);
		ap->a_result = 0;
		return (0);
	default:
		ap->a_result = EOPNOTSUPP;
		return (0);
	}
}

static int
video_mmap_single(struct dev_mmap_single_args *ap)
{
	cdev_t dev = ap->a_head.a_dev;
	vm_ooffset_t *offset = ap->a_offset;
	vm_size_t size = ap->a_size;
	vm_object_t *objp = ap->a_object;
	struct video_device *vd = dev->si_drv1;
	struct video_file *vf;
	int error;

	if (vd == NULL || vd->dying)
		return (ENXIO);

	error = devfs_get_cdevpriv(ap->a_fp, (void **)&vf);
	if (error != 0)
		return (error);

	sx_slock(&vd->cfg_sx);
	if (vd->owner != vf || vd->pool == NULL || vd->mode != VMODE_MMAP) {
		sx_sunlock(&vd->cfg_sx);
		return (EINVAL);
	}

	if (*offset >= vd->pool->map_size ||
	    size > vd->pool->map_size - *offset) {
		sx_sunlock(&vd->cfg_sx);
		return (EINVAL);
	}

	/*
	 * Hand out a reference to the object backing the whole pool; the
	 * offset selects which buffer within it gets mapped.  The VM system
	 * tracks the mapping lifetime through the object reference count,
	 * so no per-mapping bookkeeping is needed here.
	 */
	vm_object_hold(vd->pool->obj);
	vm_object_reference_locked(vd->pool->obj);
	vm_object_drop(vd->pool->obj);

	*objp = vd->pool->obj;
	sx_sunlock(&vd->cfg_sx);

	return (0);
}

int
video_register(device_t dev, struct video_device **vdp)
{
	struct video_device *vd;
	int taken[VIDEO_UNIT_RETRIES];
	int collisions, error, unit;

	vd = kmalloc(sizeof(*vd), M_VIDEO, M_WAITOK | M_ZERO);
	vd->dev = dev;

	lockinit(&vd->cfg_sx, "video_cfg", 0, LK_CANRECURSE);
	mtx_init(&vd->mtx, "video_mtx");
	STAILQ_INIT(&vd->queued);
	STAILQ_INIT(&vd->done);
	memset(&vd->sel, 0, sizeof(vd->sel));

	error = EEXIST;
	for (collisions = 0; collisions < VIDEO_UNIT_RETRIES; collisions++) {
		taken[collisions] = unit = alloc_unr(video_unrhdr);

		vd->cdev = make_dev(&video_cdevsw,
				unit,
				UID_ROOT,
				GID_VIDEO,
				0660,
				"video%d",
				unit);
		if (vd->cdev) {
			vd->cdev->si_drv1 = vd;
			error = 0;
			break;
		}
	}

	while (collisions > 0)
		free_unr(video_unrhdr, taken[--collisions]);

	if (error != 0) {
		free_unr(video_unrhdr, unit);
		device_printf(dev, "failed to create a /dev/video node: %d\n",
		    error);
		//knlist_destroy(&vd->sel.ki_note);
		mtx_uninit(&vd->mtx);
		lockuninit(&vd->cfg_sx);
		kfree(vd, M_VIDEO);
		return (error);
	}
	vd->unit = unit;

	*vdp = vd;
	device_printf(dev, "registered as /dev/video%d\n", unit);
	return (0);
}

void
video_unregister(struct video_device *vd)
{

	sx_xlock(&vd->cfg_sx);
	vd->dying = true;

	if (vd->streaming)
		video_stop(vd);

	sx_xunlock(&vd->cfg_sx);

	destroy_dev(vd->cdev);
	free_unr(video_unrhdr, vd->unit);

	video_pool_detach(vd);

	//knlist_destroy(&vd->sel.ki_note);
	mtx_uninit(&vd->mtx);
	lockuninit(&vd->cfg_sx);

	kfree(vd, M_VIDEO);
}

static int
video_modevent(module_t mod, int type, void *data)
{

	switch (type) {
	case MOD_LOAD:
		video_unrhdr = new_unrhdr(0, INT_MAX, NULL);
		return (0);
	case MOD_UNLOAD:
		delete_unrhdr(video_unrhdr);
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t video_mod = {
	"video",
	video_modevent,
	NULL,
};

DECLARE_MODULE(video, video_mod, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(video, 1);
