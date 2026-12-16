/*
 * install_os: the install.
 *
 * smoke         the backend starts, shows the welcome menu and exits
 *               when asked to; only the command table is read
 * uefi_hammer2  the baseline install: UEFI, the whole of a 100 GB disk,
 *               HAMMER2 with the default layout, no encryption, then
 *               back to the welcome menu and exit
 *
 * uefi_hammer2 checks the commands run, in order, and the fstab and
 * loader.conf written to the target.  The expected files are the
 * installer's behaviour on master f6121679f6; a change that alters
 * them on purpose updates them in the same commit.
 *
 * Nothing is really mounted in a test root, so the final "unmount
 * everything under the target", which reads the system's mount table,
 * runs no umount.
 *
 * A slice smaller than the file system's minimum (4096 MB, 10 GB for
 * HAMMER) is refused, whether it is a whole disk or an existing
 * primary partition: the default sizes would not fit in it.
 *
 * hammer2_small_disk   UEFI, a 1 GB disk
 * hammer2_small_slice  legacy BIOS, a 1 GB primary partition of a
 *                      100 GB disk ("Use Part of Disk")
 * hammer1_small_slice  the same with HAMMER
 * hammer2_min_disk     UEFI, a 4096 MB disk, the smallest accepted:
 *                      checks the label written with the default
 *                      sizes, then stops at the install form
 *
 * probe_many_disks  no recorded survey: the backend probes the system,
 *                   whose kern.disks is longer than 256 bytes, as on a
 *                   machine with many disks.  The names are of disks no
 *                   system has (sysctlbyname() below): the installer
 *                   finds none and says so, instead of reporting that
 *                   probing failed.
 */

#include <sys/types.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cases.h"

#define FAKE_DISKS	100

static const struct tfe_step smoke[] = {
	{ "welcome", "exit", NULL },
};

static const struct tfe_step uefi_hammer2[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "UEFI", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },		/* "The disk ... was formatted." */
	{ "dialog", "Use_HAMMER2", NULL },
	{ "create_subpartitions", "ok", NULL },
	/* Rows under HAMMER_WARN (50 GB) warn, for HAMMER2 too. */
	{ "confirm_dangerous_action", "ok", NULL },
	{ "install_os", "ok", NULL },
	{ "dialog", "Return_to_Welcome_Menu", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step hammer2_small_disk[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "UEFI", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "dialog", "Use_HAMMER2", NULL },
	{ "inform", "ok", NULL },		/* too small */
	{ "select_disk", "cancel", NULL },
	{ "begin_install", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step hammer2_small_slice[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "Legacy_BIOS", NULL },
	{ "select_disk", "da0", NULL },
	{ "dialog", "Use_Part_of_Disk", NULL },
	{ "select_slice", "1", NULL },
	{ "inform", "ok", NULL },		/* "you should have ..." */
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },		/* "... was formatted." */
	{ "dialog", "Use_HAMMER2", NULL },
	{ "inform", "ok", NULL },		/* too small */
	{ "select_slice", "cancel", NULL },
	{ "select_disk", "cancel", NULL },
	{ "begin_install", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step hammer1_small_slice[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "Legacy_BIOS", NULL },
	{ "select_disk", "da0", NULL },
	{ "dialog", "Use_Part_of_Disk", NULL },
	{ "select_slice", "1", NULL },
	{ "inform", "ok", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "dialog", "Use_HAMMER1", NULL },
	{ "inform", "ok", NULL },		/* too small */
	{ "select_slice", "cancel", NULL },
	{ "select_disk", "cancel", NULL },
	{ "begin_install", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step hammer2_min_disk[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "UEFI", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "dialog", "Use_HAMMER2", NULL },
	{ "create_subpartitions", "ok", NULL },
	{ "inform", "ok", NULL },		/* "Without a /build ..." */
	{ "confirm_dangerous_action", "ok", NULL },
	{ "install_os", NULL, NULL },
};

static const struct tfe_step probe_many_disks[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "UEFI", NULL },
	{ "inform", "ok", NULL },		/* "could not find any disks" */
	{ "welcome", "exit", NULL },
};

static const struct test_case cases[] = {
	{ "smoke", STEPS(smoke) },
	{ "uefi_hammer2", STEPS(uefi_hammer2),
	    .files = { "mnt/etc/fstab", "mnt/boot/loader.conf" } },
	{ "hammer2_small_disk", STEPS(hammer2_small_disk),
	    .survey = "disk_1g.survey" },
	{ "hammer2_small_slice", STEPS(hammer2_small_slice),
	    .survey = "slice_1g.survey" },
	{ "hammer1_small_slice", STEPS(hammer1_small_slice),
	    .survey = "slice_1g.survey" },
	{ "hammer2_min_disk", STEPS(hammer2_min_disk),
	    .survey = "disk_4g.survey", .status = 1 },
	{ "probe_many_disks", STEPS(probe_many_disks), .probe = 1 },
};

/*
 * The probe's kern.disks: "nodisk0 nodisk1 ... nodisk99", 890 bytes.
 * Like the kernel, it gives the size when asked without a buffer and
 * fails with ENOMEM when the buffer is too small.  Other names, the
 * probe's hw.physmem among them, go to the kernel.
 */
int
sysctlbyname(const char *name, void *oldp, size_t *oldlenp,
    const void *newp, size_t newlen)
{
	static char disks[FAKE_DISKS * 10];
	int mib[CTL_MAXNAME];
	size_t miblen, len;
	int i;

	if (strcmp(name, "kern.disks") != 0) {
		miblen = CTL_MAXNAME;
		if (sysctlnametomib(name, mib, &miblen) != 0)
			return (-1);
		return (sysctl(mib, miblen, oldp, oldlenp, newp, newlen));
	}
	if (disks[0] == '\0') {
		for (i = 0; i < FAKE_DISKS; i++) {
			len = strlen(disks);
			snprintf(disks + len, sizeof(disks) - len,
			    "%snodisk%d", i > 0 ? " " : "", i);
		}
	}
	len = strlen(disks) + 1;
	if (oldp == NULL) {
		*oldlenp = len;
		return (0);
	}
	if (*oldlenp < len) {
		memcpy(oldp, disks, *oldlenp);
		errno = ENOMEM;
		return (-1);
	}
	memcpy(oldp, disks, len);
	*oldlenp = len;
	return (0);
}

int
main(int argc, char **argv)
{
	return (run_cases(argc, argv, cases, NELEM(cases)));
}
