/*
 * storage1: disks_free() frees every disk and slice, so it must also
 * clear the selected disk and slice, which point into them.  Every new
 * survey (survey_storage()) starts with disks_free().
 */

#include "libinstaller/diskutil.h"

#include "check.h"

int
main(void)
{
	struct storage *s;
	struct disk *d;
	struct slice *sl;

	s = storage_new();
	d = disk_new(s, "da0");
	sl = slice_new(d, 1, 0xa5, 0x80, 63, 209712447);
	storage_set_selected_disk(s, d);
	storage_set_selected_slice(s, sl);
	CHECK(storage_get_selected_disk(s) == d);
	CHECK(storage_get_selected_slice(s) == sl);

	disks_free(s);
	CHECK(storage_disk_first(s) == NULL);
	CHECK(storage_get_selected_disk(s) == NULL);
	CHECK(storage_get_selected_slice(s) == NULL);

	storage_free(s);
	return (check_done());
}
