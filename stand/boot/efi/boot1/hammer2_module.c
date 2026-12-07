/*-
 * Copyright (c) 2026 The DragonFly Project.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * HAMMER2 boot module.
 *
 * The hammer2 reader (stand/lib/hammer2.c) issues all device I/O through the
 * dv_strategy() of the open_file's devsw.  This module provides the adapter
 * from that interface to the EFI Block I/O protocol of the partition being
 * probed or loaded from.
 */

#include <sys/param.h>
#include <sys/stat.h>
#include <efi.h>

#include "boot_module.h"

static int hammer2_strategy(void *, int, off_t, size_t, char *, size_t *);

static dev_info_t *devices;
static struct devsw hammer2_disk = {
	.dv_name = "hammer2",
	.dv_strategy = hammer2_strategy,
};

static int
hammer2_strategy(void *devdata, int rw, off_t blk, size_t size, char *buf,
    size_t *rsize)
{
	dev_info_t *dev = devdata;
	EFI_BLOCK_IO *blkio;
	EFI_STATUS status;
	size_t iosize, blksz, off, remainder, len;
	char *bounce, *rb_buf;

	if (dev == NULL || rw != F_READ)
		return (EINVAL);
	blkio = dev->dev;
	if (blkio == NULL || blkio->Media->BlockSize == 0)
		return (ENXIO);
	if (size == 0)
		return (EIO);

	if (rsize != NULL)
		*rsize = size;

	/*
	 * The reader works in 512-byte units while media block sizes may
	 * be larger, so reads must be aligned to the media block size.
	 * Use a bounce buffer when the request does not line up.
	 */
	blksz = blkio->Media->BlockSize;
	off = blk * DEV_BSIZE;
	remainder = off % blksz;
	bounce = NULL;
	rb_buf = buf;
	if (remainder != 0 || (size % blksz) != 0) {
		bounce = malloc(blksz);
		if (bounce == NULL)
			return (ENOMEM);
		rb_buf = bounce;
	}

	while (size > 0) {
		iosize = (bounce != NULL) ? blksz : size;
		status = blkio->ReadBlocks(blkio, blkio->Media->MediaId,
		    off / blksz, iosize, rb_buf);
		if (EFI_ERROR(status)) {
			free(bounce);
			return (efi_status_to_errno(status));
		}
		off += iosize;
		len = iosize - remainder;
		if (len > size)
			len = size;
		if (bounce != NULL)
			memcpy(buf, rb_buf + remainder, len);
		buf += len;
		size -= len;
		remainder = 0;
	}
	free(bounce);
	return (0);
}

static EFI_STATUS
probe(dev_info_t *dev)
{
	struct open_file f = {
		.f_flags = F_READ | F_PROBE,
		.f_dev = &hammer2_disk,
		.f_devdata = dev,
	};

	/* HAMMER2 is only supported directly on a GPT partition. */
	if (efi_devpath_gpt_partition(dev->devpath) == NULL ||
	    hammer2_fsops.fo_open("/", &f) != 0)
		return (EFI_UNSUPPORTED);

	hammer2_fsops.fo_close(&f);
	add_device(&devices, dev);
	return (EFI_SUCCESS);
}

static EFI_STATUS
load(const char *path, dev_info_t *dev, void **buf, size_t *size)
{
	struct open_file f = {
		.f_flags = F_READ,
		.f_dev = &hammer2_disk,
		.f_devdata = dev,
	};
	struct stat st;
	EFI_STATUS status;
	size_t resid;
	void *data;

	if (hammer2_fsops.fo_open(path, &f) != 0)
		return (EFI_NOT_FOUND);
	status = EFI_INVALID_PARAMETER;
	if (hammer2_fsops.fo_stat(&f, &st) != 0 || !S_ISREG(st.st_mode) ||
	    st.st_size <= 0 || st.st_size > UINT32_MAX)
		goto out;
	status = BS->AllocatePool(EfiLoaderData, st.st_size, &data);
	if (status != EFI_SUCCESS)
		goto out;
	if (hammer2_fsops.fo_read(&f, data, st.st_size, &resid) != 0 || resid) {
		BS->FreePool(data);
		status = EFI_DEVICE_ERROR;
		goto out;
	}
	*buf = data;
	*size = st.st_size;
out:
	hammer2_fsops.fo_close(&f);
	return (status);
}

static void
status(void)
{
	dev_info_t *dev;
	int i;

	for (dev = devices, i = 0; dev != NULL; dev = dev->next, i++)
		;

	printf("%s found ", hammer2_module.name);
	switch (i) {
	case 0:
		printf("no partitions\n");
		break;
	case 1:
		printf("%d partition\n", i);
		break;
	default:
		printf("%d partitions\n", i);
		break;
	}
}

static dev_info_t *
_devices(void)
{
	return (devices);
}

const boot_module_t hammer2_module = {
	.name = "HAMMER2",
	.probe = probe,
	.load = load,
	.status = status,
	.devices = _devices,
};
