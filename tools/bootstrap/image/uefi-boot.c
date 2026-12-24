/* Add a protective MBR, GPT and DragonFly label around an existing UFS root. */
#include <sys/stat.h>
#include <err.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

/* Darwin already defines uuid_t as a byte array. */
#define uuid_t dfly_uuid_t
#include "../../../sys/sys/gpt.h"
#include "../../../sys/sys/disklabel64.h"
#undef uuid_t
#include "../../../sys/sys/diskmbr.h"
#include "../../../sys/sys/dtype.h"

enum { sector = 512, mib = 1024 * 1024, esp_size = 64 * mib,
    slice = mib + esp_size, root = slice + mib };

static struct uuid
new_uuid(void)
{
	struct uuid id;

	arc4random_buf(&id, sizeof(id));
	id.time_hi_and_version = (id.time_hi_and_version & 0xfff) | 0x4000;
	id.clock_seq_hi_and_reserved = (id.clock_seq_hi_and_reserved & 0x3f) | 0x80;
	return id;
}

static void
write_at(int fd, off_t offset, const void *data, size_t size)
{
	ssize_t n = pwrite(fd, data, size, offset);

	if (n < 0)
		err(1, "pwrite");
	if ((size_t)n != size)
		errx(1, "Short disk image write");
}

static void
write_gpt(int fd, off_t end)
{
	struct dos_partition pmbr = { .dp_typ = DOSPTYP_PMBR, .dp_ssect = 2,
	    .dp_ehd = 0xff, .dp_esect = 0xff, .dp_ecyl = 0xff, .dp_start = 1 };
	uint16_t magic = DOSMAGIC;
	struct gpt_ent entries[128] = {
		{ .ent_type = GPT_ENT_TYPE_EFI, .ent_uuid = new_uuid(),
		  .ent_lba_start = mib / sector, .ent_lba_end = slice / sector - 1 },
		{ .ent_type = GPT_ENT_TYPE_DRAGONFLY_LABEL64, .ent_uuid = new_uuid(),
		  .ent_lba_start = slice / sector, .ent_lba_end = end / sector - 1 }
	};
	const uint64_t blocks = sizeof(entries) / sector;
	const uint64_t last = end / sector + blocks;
	struct gpt_hdr hdr = {
		.hdr_sig = GPT_HDR_SIG, .hdr_revision = GPT_HDR_REVISION,
		.hdr_size = offsetof(struct gpt_hdr, padding), .hdr_uuid = new_uuid(),
		.hdr_lba_start = 2 + blocks, .hdr_lba_end = end / sector - 1,
		.hdr_entries = 128, .hdr_entsz = sizeof(entries[0]),
		.hdr_crc_table = crc32(0, (const Bytef *)entries, sizeof(entries))
	};

	pmbr.dp_size = last;
	write_at(fd, DOSPARTOFF, &pmbr, sizeof(pmbr));
	write_at(fd, DOSMAGICOFF, &magic, sizeof(magic));
	for (int backup = 0; backup < 2; ++backup) {
		hdr.hdr_lba_self = backup ? last : 1;
		hdr.hdr_lba_alt = backup ? 1 : last;
		hdr.hdr_lba_table = backup ? last - blocks : 2;
		hdr.hdr_crc_self = 0;
		hdr.hdr_crc_self = crc32(0, (const Bytef *)&hdr, hdr.hdr_size);
		write_at(fd, hdr.hdr_lba_table * sector, entries, sizeof(entries));
		write_at(fd, hdr.hdr_lba_self * sector, &hdr, sizeof(hdr));
	}
	if (ftruncate(fd, (last + 1) * sector))
		err(1, "ftruncate");
}

int
main(int argc, char **argv)
{
	struct stat st;
	struct disklabel64 label = {0};
	int fd;

	if (argc != 2)
		errx(1, "usage: uefi-boot uefi.img");
	fd = open(argv[1], O_RDWR);
	if (fd < 0 || fstat(fd, &st))
		err(1, "%s", argv[1]);
	if (!S_ISREG(st.st_mode) || st.st_size <= root ||
	    st.st_size % 4096 || st.st_size / sector > UINT32_MAX - 64)
		errx(1, "Invalid UFS image size");

	label.d_magic = DISKMAGIC64;
	label.d_align = label.d_bbase = 4096;
	label.d_npartitions = MAXPARTITIONS64;
	label.d_stor_uuid = new_uuid();
	label.d_pbase = root - slice;
	label.d_pstop = label.d_abase = st.st_size - slice;
	label.d_total_size = label.d_abase + label.d_align;
	label.d_partitions[0].p_boffset = label.d_pbase;
	label.d_partitions[0].p_bsize = st.st_size - root;
	label.d_partitions[0].p_fstype = FS_BSDFFS;
	label.d_partitions[0].p_type_uuid = (struct uuid)GPT_ENT_TYPE_DRAGONFLY_UFS1;
	label.d_partitions[0].p_stor_uuid = new_uuid();
	label.d_crc = crc32(0, (const Bytef *)&label.d_magic,
	    sizeof(label) - offsetof(struct disklabel64, d_magic));
	write_at(fd, slice, &label, sizeof(label));
	write_at(fd, slice + label.d_abase, &label, sizeof(label));
	write_gpt(fd, slice + label.d_total_size);
	if (close(fd))
		err(1, "close");
	return 0;
}
