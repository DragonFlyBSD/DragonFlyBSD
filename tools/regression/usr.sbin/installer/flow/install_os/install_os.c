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
 */

#include "cases.h"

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

static const struct test_case cases[] = {
	{ "smoke", STEPS(smoke) },
	{ "uefi_hammer2", STEPS(uefi_hammer2),
	    .files = { "mnt/etc/fstab", "mnt/boot/loader.conf" } },
};

int
main(int argc, char **argv)
{
	return (run_cases(argc, argv, cases, NELEM(cases)));
}
