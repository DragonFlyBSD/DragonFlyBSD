/*
 * uefi_hammer2: the baseline install.  UEFI, the whole of a 100 GB disk,
 * HAMMER2 with the default layout, no encryption, then back to the
 * welcome menu and exit.
 *
 * Checks the commands run, in order, and the fstab and loader.conf
 * written to the target.  The expected files are the installer's
 * behaviour on master f6121679f6; a change that alters them on purpose
 * updates them in the same commit.
 *
 * Nothing is really mounted in a test root, so the final "unmount
 * everything under the target", which reads the system's mount table,
 * runs no umount.
 */

#include "check.h"
#include "inst.h"
#include "tfe.h"

static const struct tfe_step steps[] = {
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
#define NSTEPS	((int)(sizeof(steps) / sizeof(steps[0])))

int
main(void)
{
	struct inst in;
	int used, status;

	if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
	    inst_start(&in, NULL) != 0) {
		inst_cleanup(&in);
		return (2);
	}
	inst_timeout(&in, 240);

	used = tfe_run(in.rendezvous, steps, NSTEPS, stdout);
	status = inst_wait(&in);

	CHECK_MSG(used == NSTEPS, "used %d of %d steps", used, NSTEPS);
	CHECK_MSG(status == 0, "backend exit status %d", status);
	CHECK(inst_compare(&in, NULL, TEST_DIR "/commands.expected") == 0);
	CHECK(inst_compare(&in, "mnt/etc/fstab",
	    TEST_DIR "/fstab.expected") == 0);
	CHECK(inst_compare(&in, "mnt/boot/loader.conf",
	    TEST_DIR "/loader.conf.expected") == 0);

	inst_cleanup(&in);
	return (check_done());
}
