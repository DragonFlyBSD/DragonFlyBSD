/*-
 * Copyright (c) 2026 Leding Li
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

/* Use libstand's BOOT PFS reader on whole GPT partitions. */
#include <sys/param.h>
#include <sys/stat.h>
#include <efi.h>

#include "boot_module.h"

/* Linking read.o for this flag would pull in libstand's open() path. */
int no_io_error;

static dev_info_t *devices;
static struct devsw disk = {
	.dv_strategy = efipart_strategy
};

static EFI_STATUS
probe(dev_info_t *dev)
{
	struct efi_devdesc desc = { .d_kind.efidisk.data = dev->dev };
	struct open_file f = {
		.f_flags = F_PROBE, .f_dev = &disk, .f_devdata = &desc
	};

	if (efi_gpt_partition(dev->devpath) == NULL ||
	    hammer2_fsops.fo_open("/", &f) != 0)
		return (EFI_UNSUPPORTED);
	hammer2_fsops.fo_close(&f);
	add_device(&devices, dev);
	return (EFI_SUCCESS);
}

static EFI_STATUS
load(const char *path, dev_info_t *dev, void **buf, size_t *size)
{
	struct efi_devdesc desc = { .d_kind.efidisk.data = dev->dev };
	struct open_file f = { .f_dev = &disk, .f_devdata = &desc };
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
	int count = 0;

	for (dev = devices; dev != NULL; dev = dev->next)
		count++;
	printf("HAMMER2 found %d partition%s\n", count, count == 1 ? "" : "s");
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
	.devices = _devices
};
