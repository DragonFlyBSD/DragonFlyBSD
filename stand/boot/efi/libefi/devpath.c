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

#include <efi.h>
#include <efilib.h>

/*
 * Return the terminal node of (path) if it is a MEDIA/HARDDRIVE node
 * describing a GPT partition (MBR type EFI_PARTITION_TABLE_HEADER,
 * signature type GUID), i.e. the partition that the EFI handle
 * carrying (path) represents.  Return NULL otherwise.
 */
const HARDDRIVE_DEVICE_PATH *
efi_devpath_gpt_partition(EFI_DEVICE_PATH *path)
{
	const HARDDRIVE_DEVICE_PATH *hd;

	while (!IsDevicePathEnd(path)) {
		if (DevicePathNodeLength(path) < sizeof(*path))
			return (NULL);
		if (IsDevicePathEnd(NextDevicePathNode(path)))
			break;
		path = NextDevicePathNode(path);
	}
	if (DevicePathType(path) != MEDIA_DEVICE_PATH ||
	    DevicePathSubType(path) != MEDIA_HARDDRIVE_DP ||
	    DevicePathNodeLength(path) < sizeof(*hd))
		return (NULL);
	hd = (const void *)path;
	if (hd->MBRType != MBR_TYPE_EFI_PARTITION_TABLE_HEADER ||
	    hd->SignatureType != SIGNATURE_TYPE_GUID)
		return (NULL);
	return (hd);
}
