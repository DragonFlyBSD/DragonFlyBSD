/* Install BIOS boot blocks in the reserved area before the UFS1 superblock. */
#include <err.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "../../../sys/sys/disklabel32.h"
#include "../../../sys/sys/diskmbr.h"
#include "../../../sys/sys/dtype.h"

enum { sector = 512, start = 2048, boot_size = 8192 };

static void
read_boot(const char *path, unsigned char *data, size_t size)
{
	FILE *fp = fopen(path, "rb");

	if (fp == NULL)
		err(1, "%s", path);
	if (fread(data, 1, size, fp) != size || getc(fp) != EOF || ferror(fp))
		errx(1, "%s: invalid boot block", path);
	if (fclose(fp))
		err(1, "%s", path);
}

int
main(int argc, char **argv)
{
	static unsigned char header[start * sector + boot_size];
	struct disklabel32 label = {0};
	struct dos_partition slice = {0};
	struct stat st;
	FILE *disk;

	if (argc != 4)
		errx(1, "usage: pc-boot mbr boot pc.img");
	disk = fopen(argv[3], "r+b");
	if (disk == NULL || fstat(fileno(disk), &st))
		err(1, "%s", argv[3]);
	if (!S_ISREG(st.st_mode) || st.st_size <= (off_t)sizeof(header) ||
	    st.st_size % sector || st.st_size / sector > UINT32_MAX)
		errx(1, "Invalid UFS image size");
	read_boot(argv[1], header, sector);
	read_boot(argv[2], header + start * sector, boot_size);

	slice.dp_flag = 0x80;
	slice.dp_typ = DOSPTYP_DFLYBSD;
	slice.dp_shd = slice.dp_ssect = slice.dp_scyl = 0xff;
	slice.dp_ehd = slice.dp_esect = slice.dp_ecyl = 0xff;
	slice.dp_start = start;
	slice.dp_size = st.st_size / sector - start;
	memcpy(header + DOSPARTOFF, &slice, sizeof(slice));

	label.d_magic = label.d_magic2 = DISKMAGIC32;
	label.d_type = DTYPE_ESDI;
	label.d_secsize = sector;
	label.d_nsectors = 63;
	label.d_ntracks = 255;
	label.d_secpercyl = label.d_nsectors * label.d_ntracks;
	label.d_secperunit = slice.dp_size;
	label.d_ncylinders = slice.dp_size / label.d_secpercyl;
	label.d_rpm = 3600;
	label.d_interleave = 1;
	label.d_npartitions = RAW_PART + 1;
	label.d_bbsize = label.d_sbsize = boot_size;
	/* On-disk disklabel32 offsets are absolute, including partition c. */
	label.d_partitions[RAW_PART].p_offset = start;
	label.d_partitions[RAW_PART].p_size = slice.dp_size;
	label.d_partitions[0] = label.d_partitions[RAW_PART];
	label.d_partitions[0].p_fstype = FS_BSDFFS;
	label.d_partitions[0].p_fsize = 2048;
	label.d_partitions[0].p_frag = 8;
	label.d_checksum = dkcksum32(&label);
	memcpy(header + (start + 1) * sector, &label, sizeof(label));
	if (fwrite(header, 1, sizeof(header), disk) != sizeof(header) ||
	    fclose(disk))
		err(1, "Writing boot blocks");
	return 0;
}
