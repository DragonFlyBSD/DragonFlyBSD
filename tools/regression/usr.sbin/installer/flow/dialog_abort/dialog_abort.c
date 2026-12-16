/*
 * dialog_abort: the frontend aborts while a dialog
 * (dfui_be_present_dialog()) is shown, as the curses frontend does on
 * ^C.  The backend must end as it does when any other form is aborted:
 * abort_backend(), exit status 1.
 *
 * uefi            the UEFI or legacy BIOS question
 * command_failed  "Command Failed!" after newfs_hammer2 fails
 * bootblocks      "Bootblock Install Failed" after boot0cfg fails
 * netboot         the NetBoot installation services question
 */

#include <stdio.h>

#include "check.h"
#include "inst.h"
#include "tfe.h"

#define NELEM(a)	((int)(sizeof(a) / sizeof((a)[0])))

static const struct tfe_step uefi[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", NULL, NULL },
};

static const struct tfe_step command_failed[] = {
	{ "welcome", "install", NULL },
	{ "begin_install", "proceed", NULL },
	{ "dialog", "UEFI", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "dialog", "Use_HAMMER2", NULL },
	{ "create_subpartitions", "ok", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "dialog", NULL, NULL },
};

static const struct tfe_step bootblocks[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "install_bootblocks", NULL },
	{ "install_bootstrap", "ok", NULL },
	{ "dialog", NULL, NULL },
};

static const struct tfe_step netboot[] = {
	{ "welcome", "configure_netboot", NULL },
	{ "dialog", NULL, NULL },
};

static const struct {
	const char		*name;
	const struct tfe_step	*steps;
	int			 nsteps;
	const char		*fail;
} cases[] = {
	{ "uefi", uefi, NELEM(uefi), NULL },
	{ "command_failed", command_failed, NELEM(command_failed),
	    "newfs_hammer2=1" },
	{ "bootblocks", bootblocks, NELEM(bootblocks), "boot0cfg=1" },
	{ "netboot", netboot, NELEM(netboot), NULL },
};

int
main(void)
{
	struct inst in;
	int i, used, status;

	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < NELEM(cases); i++) {
		printf("== %s\n", cases[i].name);
		if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
		    inst_start(&in, cases[i].fail != NULL ?
		    cases[i].fail : "") != 0) {
			inst_cleanup(&in);
			return (2);
		}
		inst_timeout(&in, 120);

		used = tfe_run(in.rendezvous, cases[i].steps,
		    cases[i].nsteps, stdout);
		status = inst_wait(&in);

		CHECK_MSG(used == cases[i].nsteps, "%s: used %d of %d steps",
		    cases[i].name, used, cases[i].nsteps);
		CHECK_MSG(status == 1, "%s: backend exit status %d",
		    cases[i].name, status);

		inst_cleanup(&in);
	}
	return (check_done());
}
