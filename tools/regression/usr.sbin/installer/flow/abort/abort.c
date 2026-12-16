/*
 * abort: the frontend or the backend ends early.
 *
 * The frontend aborts while a dialog (dfui_be_present_dialog()) is
 * shown, as the curses frontend does on ^C.  The backend must end as
 * it does when any other form is aborted: abort_backend(), exit
 * status 1.
 *
 * dialog_uefi            the UEFI or legacy BIOS question
 * dialog_command_failed  "Command Failed!" after newfs_hammer2 fails
 * dialog_bootblocks      "Bootblock Install Failed" after boot0cfg
 *                        fails
 * dialog_netboot         the NetBoot installation services question
 *
 * sigpipe: the test frontend must survive writing to a backend that is
 * gone.  When the backend crashes between two messages, the frontend's
 * next request goes to a pipe with no reader; that has to fail with
 * EPIPE, so the test reports the crash and cleans up, instead of being
 * killed by SIGPIPE with nothing printed.  The backend cannot be made
 * to die at that exact point, so after a normal run of the test
 * frontend this writes to a pipe whose reader is closed, as the
 * frontend would.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "cases.h"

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

static const struct tfe_step welcome_exit[] = {
	{ "welcome", "exit", NULL },
};

/* A write to a pipe without a reader fails, and SIGPIPE is ignored. */
static int
epipe(const struct inst *in __unused)
{
	int fds[2];
	ssize_t n;

	if (pipe(fds) != 0)
		return (1);
	close(fds[0]);
	n = write(fds[1], "R", 1);
	close(fds[1]);
	if (n == -1 && errno == EPIPE)
		return (0);
	fprintf(stderr, "write returned %zd (%s)\n", n,
	    n == -1 ? strerror(errno) : "no error");
	return (1);
}

static const struct test_case cases[] = {
	{ "dialog_uefi", STEPS(uefi), .status = 1 },
	{ "dialog_command_failed", STEPS(command_failed),
	    .fail = "newfs_hammer2=1", .status = 1 },
	{ "dialog_bootblocks", STEPS(bootblocks), .fail = "boot0cfg=1",
	    .status = 1 },
	{ "dialog_netboot", STEPS(netboot), .status = 1 },
	{ "sigpipe", STEPS(welcome_exit), .check = epipe },
};

int
main(int argc, char **argv)
{
	return (run_cases(argc, argv, cases, NELEM(cases)));
}
